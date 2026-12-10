// Exchangeable voter agents stored as municipal counts. C++17, C ABI.
// Prediction accepts features only. A separate calibration API accepts
// historical municipal vote targets and returns aggregate loss gradients.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace {
thread_local std::string last_error;
constexpr int NF = 7;
constexpr double EPS = 1e-12;

// Forward derivatives remove eleven extra simulator evaluations per optimizer
// iteration. All calibration uses the full municipal resolution.
struct D {
    double v;
    double g[11]{};
    D(double value=0):v(value){}
};
D operator+(const D&a,const D&b){D r(a.v+b.v);for(int k=0;k<11;++k)r.g[k]=a.g[k]+b.g[k];return r;}
D operator-(const D&a,const D&b){D r(a.v-b.v);for(int k=0;k<11;++k)r.g[k]=a.g[k]-b.g[k];return r;}
D operator*(const D&a,const D&b){D r(a.v*b.v);for(int k=0;k<11;++k)r.g[k]=a.g[k]*b.v+a.v*b.g[k];return r;}
D operator/(const D&a,const D&b){D r(a.v/b.v);for(int k=0;k<11;++k)r.g[k]=(a.g[k]-r.v*b.g[k])/b.v;return r;}
D operator*(const D&a,double b){D r(a.v*b);for(int k=0;k<11;++k)r.g[k]=a.g[k]*b;return r;}
D operator+(const D&a,double b){D r=a;r.v+=b;return r;}
D operator-(const D&a,double b){D r=a;r.v-=b;return r;}
D dexp(const D&a){D r(std::exp(a.v));for(int k=0;k<11;++k)r.g[k]=r.v*a.g[k];return r;}
D dlog(const D&a){D r(std::log(a.v));for(int k=0;k<11;++k)r.g[k]=a.g[k]/a.v;return r;}
D dfloor(const D&a,double floor){return a.v>floor?a:D(floor);}
void softmax_d(const std::vector<D>& u,std::vector<D>& result){
    if(u.empty())return;
    double top=u[0].v;for(const auto&v:u)top=std::max(top,v.v);
    D sum;
    for(size_t i=0;i<u.size();++i){result[i]=dexp(u[i]-top);sum=sum+result[i];}
    for(auto& v:result)v=v/sum;
}

double clip(double x, double lo, double hi) { return std::max(lo,std::min(hi,x)); }
double logistic(double x) { return 1.0/(1.0+std::exp(-clip(x,-40.0,40.0))); }

void softmax(const std::vector<double>& logits, std::vector<double>& result) {
    if (logits.empty()) return;
    const double top = *std::max_element(logits.begin(), logits.end());
    double total = 0;
    for (size_t i=0;i<logits.size();++i) { result[i]=std::exp(logits[i]-top); total+=result[i]; }
    if (!(total>0) || !std::isfinite(total)) throw std::runtime_error("Invalid softmax");
    for (double& value:result) value/=total;
}

void multinomial(int total, const std::vector<double>& probabilities,
                 std::vector<int>& out, std::mt19937_64& rng) {
    int left=total;
    double mass=std::accumulate(probabilities.begin(),probabilities.end(),0.0);
    std::fill(out.begin(),out.end(),0);
    for (size_t i=0;i+1<probabilities.size();++i) {
        if (left<=0) break;
        const double p = mass>EPS ? clip(probabilities[i]/mass,0.0,1.0) : 0.0;
        const int draw = p>0 ? (p>=1?left:std::binomial_distribution<int>(left,p)(rng)) : 0;
        out[i]=draw; left-=draw; mass=std::max(0.0,mass-probabilities[i]);
    }
    out.back()=left;
}

struct Model {
    int n,p,m,steps;
    const int *party,*active;
    const double *features,*spatial,*lag,*party_money,*legenda,*weight,*theta;
    double inertia,social;
    std::vector<std::vector<int>> members;
    std::vector<double> traits,funding;
    Model(int n_,int p_,int m_,int steps_,const int* party_,const int* active_,const double* x,
          const double* space,const double* lag_,const double* pm,const double* leg,
          const double* w,const double* th,double in,double so)
        :n(n_),p(p_),m(m_),steps(steps_),party(party_),active(active_),features(x),spatial(space),lag(lag_),
         party_money(pm),legenda(leg),weight(w),theta(th),inertia(in),social(so),members(p_),traits(n_),funding(n_) {
        if(n<1||p<1||m<1||steps<1||in<0||in>=1||so<0) throw std::runtime_error("Invalid model dimensions/options");
        for(int i=0;i<n;++i){
            if(party[i]<0||party[i]>=p) throw std::runtime_error("Invalid candidate party");
            if(active[i])members[party[i]].push_back(i);
            funding[i]=features[i*NF]*theta[0];
            for(int j=1;j<NF;++j) traits[i]+=features[i*NF+j]*theta[j];
        }
    }

    void run(double* out, int agents, uint64_t seed, double sigma_candidate,
             double sigma_party,double* local_out=nullptr) const {
        const bool stochastic = agents>0;
        const int d=n+p;
        std::fill(out,out+d,0.0);
        std::mt19937_64 rng(seed);
        std::normal_distribution<double> normal(0,1);
        std::vector<double> candidate_shock(n,0),party_shock(p,0);
        if(stochastic){
            for(double& s:candidate_shock) s=sigma_candidate*normal(rng);
            for(double& s:party_shock) s=sigma_party*normal(rng);
        }
        const double total_weight=std::accumulate(weight,weight+m,0.0);
        if(!(total_weight>0)) throw std::runtime_error("Empty electorate weights");
        std::vector<double> q(d),target(d),party_q(p),nominal_q(p),party_logits(p),party_prob(p);
        std::vector<double> cand_base(n),leg_rate(p);
        std::vector<int> counts(d),retained(d),draws(d);
        for(int g=0;g<p;++g) leg_rate[g]=logistic(std::log(clip(legenda[g],1e-5,1-1e-5)/(1-clip(legenda[g],1e-5,1-1e-5)))+theta[10]);
        for(int municipality=0;municipality<m;++municipality){
            if(weight[municipality]<=0) continue;
            const int a=stochastic?std::max(1,static_cast<int>(std::llround(agents*weight[municipality]/total_weight))):0;
            for(int i=0;i<n;++i) cand_base[i]=traits[i]+theta[9]*spatial[municipality*n+i]+candidate_shock[i];
            for(int g=0;g<p;++g) party_logits[g]=theta[7]*std::log(std::max(EPS,lag[municipality*p+g]))+party_shock[g];
            softmax(party_logits,party_prob);
            std::fill(q.begin(),q.end(),0.0);
            for(int g=0;g<p;++g){
                const auto& ids=members[g];
                std::vector<double> u(ids.size()),pr(ids.size());
                for(size_t j=0;j<ids.size();++j) u[j]=cand_base[ids[j]];
                softmax(u,pr);
                for(size_t j=0;j<ids.size();++j) q[ids[j]]=party_prob[g]*(1-leg_rate[g])*pr[j];
                q[n+g]=party_prob[g]*(ids.empty()?1.0:leg_rate[g]);
            }
            if(stochastic){multinomial(a,q,counts,rng);for(int k=0;k<d;++k)q[k]=static_cast<double>(counts[k])/a;}
            for(int step=0;step<steps;++step){
                const double progress=static_cast<double>(step+1)/steps;
                std::fill(party_q.begin(),party_q.end(),0.0);
                std::fill(nominal_q.begin(),nominal_q.end(),0.0);
                for(int i=0;i<n;++i){party_q[party[i]]+=q[i];nominal_q[party[i]]+=q[i];}
                for(int g=0;g<p;++g){
                    party_q[g]+=q[n+g];
                    party_logits[g]=theta[7]*std::log(std::max(EPS,lag[municipality*p+g]))
                        +theta[8]*party_money[g]*progress+party_shock[g]
                        +social*std::log(std::max(0.01,party_q[g]*p));
                }
                softmax(party_logits,party_prob);
                std::fill(target.begin(),target.end(),0.0);
                for(int g=0;g<p;++g){
                    const auto& ids=members[g];
                    std::vector<double> u(ids.size()),pr(ids.size());
                    for(size_t j=0;j<ids.size();++j){
                        const int i=ids[j];
                        const double local_support=nominal_q[g]>EPS?q[i]/nominal_q[g]:1.0/std::max<size_t>(1,ids.size());
                        u[j]=cand_base[i]+funding[i]*progress+social*std::log(std::max(0.01,local_support*ids.size()));
                    }
                    softmax(u,pr);
                    for(size_t j=0;j<ids.size();++j)target[ids[j]]=party_prob[g]*(1-leg_rate[g])*pr[j];
                    target[n+g]=party_prob[g]*(ids.empty()?1.0:leg_rate[g]);
                }
                if(stochastic){
                    int stay=0;
                    for(int k=0;k<d;++k){
                        retained[k]=counts[k]>0?std::binomial_distribution<int>(counts[k],inertia)(rng):0;
                        stay+=retained[k];
                    }
                    multinomial(a-stay,target,draws,rng);
                    for(int k=0;k<d;++k){counts[k]=retained[k]+draws[k];q[k]=static_cast<double>(counts[k])/a;}
                }else for(int k=0;k<d;++k)q[k]=inertia*q[k]+(1-inertia)*target[k];
            }
            for(int k=0;k<d;++k){out[k]+=weight[municipality]*q[k];if(local_out)local_out[municipality*d+k]=weight[municipality]*q[k];}
        }
    }

    void jacobian(double* out,double* jac,const double* observed=nullptr,
                  const double* observed_weights=nullptr,double* local_loss=nullptr,
                  double* local_gradient=nullptr,double* hhi=nullptr,double* hhi_gradient=nullptr,
                  double* local_votes=nullptr) const {
        const int d=n+p;
        std::fill(out,out+d,0.0);std::fill(jac,jac+d*11,0.0);
        if(observed){std::fill(local_loss,local_loss+2,0.0);std::fill(local_gradient,local_gradient+22,0.0);}
        std::vector<D> square_sum(n);
        std::vector<D> th(11),trait(n),fund(n),base(n),rate(p);
        for(int k=0;k<11;++k){th[k]=D(theta[k]);th[k].g[k]=1;}
        for(int i=0;i<n;++i){fund[i]=th[0]*features[i*NF];for(int k=1;k<NF;++k)trait[i]=trait[i]+th[k]*features[i*NF+k];}
        for(int g=0;g<p;++g){
            double prior=clip(legenda[g],1e-5,1-1e-5);
            D z=th[10]+std::log(prior/(1-prior));
            rate[g]=D(1)/(D(1)+dexp(z*-1));
        }
        std::vector<D> q(d),target(d),pq(p),nq(p),u(p),pr(p);
        for(int m0=0;m0<m;++m0){
            if(weight[m0]<=0)continue;
            for(int i=0;i<n;++i)base[i]=trait[i]+th[9]*spatial[m0*n+i];
            for(int g=0;g<p;++g)u[g]=th[7]*std::log(std::max(EPS,lag[m0*p+g]));
            softmax_d(u,pr);std::fill(q.begin(),q.end(),D(0));
            for(int g=0;g<p;++g){
                const auto& ids=members[g];std::vector<D> a(ids.size()),b(ids.size());
                for(size_t j=0;j<ids.size();++j)a[j]=base[ids[j]];
                softmax_d(a,b);
                for(size_t j=0;j<ids.size();++j)q[ids[j]]=pr[g]*(D(1)-rate[g])*b[j];
                q[n+g]=pr[g]*(ids.empty()?D(1):rate[g]);
            }
            for(int step=0;step<steps;++step){
                double progress=static_cast<double>(step+1)/steps;
                std::fill(pq.begin(),pq.end(),D(0));std::fill(nq.begin(),nq.end(),D(0));
                for(int i=0;i<n;++i){pq[party[i]]=pq[party[i]]+q[i];nq[party[i]]=nq[party[i]]+q[i];}
                for(int g=0;g<p;++g){
                    pq[g]=pq[g]+q[n+g];
                    u[g]=th[7]*std::log(std::max(EPS,lag[m0*p+g]))+th[8]*(party_money[g]*progress)
                         +dlog(dfloor(pq[g]*p,0.01))*social;
                }
                softmax_d(u,pr);std::fill(target.begin(),target.end(),D(0));
                for(int g=0;g<p;++g){
                    const auto& ids=members[g];std::vector<D> a(ids.size()),b(ids.size());
                    for(size_t j=0;j<ids.size();++j){
                        int i=ids[j];
                        D support=nq[g].v>EPS?q[i]/nq[g]:D(1.0/std::max<size_t>(1,ids.size()));
                        a[j]=base[i]+fund[i]*progress+dlog(dfloor(support*ids.size(),0.01))*social;
                    }
                    softmax_d(a,b);
                    for(size_t j=0;j<ids.size();++j)target[ids[j]]=pr[g]*(D(1)-rate[g])*b[j];
                    target[n+g]=pr[g]*(ids.empty()?D(1):rate[g]);
                }
                for(int k=0;k<d;++k)q[k]=q[k]*inertia+target[k]*(1-inertia);
            }
            for(int k=0;k<d;++k){out[k]+=weight[m0]*q[k].v;for(int j=0;j<11;++j)jac[k*11+j]+=weight[m0]*q[k].g[j];}
            if(local_votes)for(int k=0;k<d;++k)local_votes[m0*d+k]=weight[m0]*q[k].v;
            if(hhi)for(int i=0;i<n;++i){D count=q[i]*weight[m0];square_sum[i]=square_sum[i]+count*count;}
            if(observed && observed_weights[m0]>0){
                const double w=observed_weights[m0];
                std::vector<D> predicted_party(p);
                std::vector<double> observed_party(p,0.0);
                for(int i=0;i<n;++i){
                    const double y=observed[m0*d+i];
                    const double delta=std::sqrt(q[i].v+EPS)-std::sqrt(y+EPS);
                    local_loss[0]+=w*delta*delta;
                    const double factor=w*(1-std::sqrt((y+EPS)/(q[i].v+EPS)));
                    for(int j=0;j<11;++j)local_gradient[j]+=factor*q[i].g[j];
                    predicted_party[party[i]]=predicted_party[party[i]]+q[i];
                    observed_party[party[i]]+=y;
                }
                for(int g=0;g<p;++g){
                    predicted_party[g]=predicted_party[g]+q[n+g];observed_party[g]+=observed[m0*d+n+g];
                    const double delta=std::sqrt(predicted_party[g].v+EPS)-std::sqrt(observed_party[g]+EPS);
                    local_loss[1]+=w*delta*delta;
                    const double factor=w*(1-std::sqrt((observed_party[g]+EPS)/(predicted_party[g].v+EPS)));
                    for(int j=0;j<11;++j)local_gradient[11+j]+=factor*predicted_party[g].g[j];
                }
            }
        }
        if(hhi)for(int i=0;i<n;++i){
            D total(out[i]);for(int j=0;j<11;++j)total.g[j]=jac[i*11+j];
            D concentration=out[i]>1e-8?square_sum[i]/(total*total):D(0);
            hhi[i]=concentration.v;for(int j=0;j<11;++j)hhi_gradient[i*11+j]=concentration.g[j];
        }
    }
};

double allocate_impl(int n,int p,int seats,int rule,const int* party,const int* active,const int* list,
                     const double* votes,const double* legenda,const double* ages,int* elected,
                     bool apply_candidate_floors=true, double fixed_quotient=0){
    if(n<1||p<1||seats<1||seats>n||rule<0||rule>3)throw std::runtime_error("Invalid allocation dimensions/rule");
    int groups=0;
    for(int g=0;g<p;++g){if(list[g]<0)throw std::runtime_error("Negative list");groups=std::max(groups,list[g]+1);}
    std::vector<std::vector<int>> members(groups);
    std::vector<double> total(groups,0);
    std::fill(elected,elected+n,0);
    for(int i=0;i<n;++i){
        if(party[i]<0||party[i]>=p||votes[i]<0||!std::isfinite(votes[i]))throw std::runtime_error("Invalid candidate vote/party");
        int g=list[party[i]];if(active[i])members[g].push_back(i);total[g]+=votes[i];
    }
    for(int j=0;j<p;++j){if(legenda[j]<0||!std::isfinite(legenda[j]))throw std::runtime_error("Invalid legenda votes");total[list[j]]+=legenda[j];}
    auto better=[&](int a,int b){if(votes[a]!=votes[b])return votes[a]>votes[b];if(ages[a]!=ages[b])return ages[a]>ages[b];return a<b;};
    for(auto& v:members)std::stable_sort(v.begin(),v.end(),better);
    const double valid=std::accumulate(total.begin(),total.end(),0.0);
    if(!(valid>0))throw std::runtime_error("No valid votes");
    const double ratio=valid/seats;
    const double qe=fixed_quotient>0 ? fixed_quotient : std::max(1.0,std::ceil(ratio-0.5)); // fraction == .5 rounds down
    if(rule==0 && *std::max_element(total.begin(),total.end())<qe){
        std::vector<int> all;for(int i=0;i<n;++i)if(active[i])all.push_back(i);
        if(static_cast<int>(all.size())<seats)throw std::runtime_error("Insufficient active candidates");
        std::stable_sort(all.begin(),all.end(),better);
        for(int k=0;k<seats;++k)elected[all[k]]=1;
        return qe;
    }
    std::vector<int> qp(groups,0),extra(groups,0),position(groups,0);
    int filled=0;
    const double initial_floor=rule==0||!apply_candidate_floors?0:0.1*qe;
    for(int g=0;g<groups;++g){
        qp[g]=static_cast<int>(std::floor(total[g]/qe+1e-12));
        for(int k=0;k<qp[g]&&position[g]<static_cast<int>(members[g].size());++k){
            int i=members[g][position[g]];
            if(votes[i]+EPS<initial_floor)break;
            elected[i]=1;++position[g];++filled;
        }
    }
    if(filled>seats)throw std::runtime_error("Initial allocation exceeded chamber size");
    int phase=0;
    while(filled<seats){
        int best=-1;
        for(int g=0;g<groups;++g){
            if(position[g]>=static_cast<int>(members[g].size()))continue;
            const bool party_ok=rule==0?total[g]+EPS>=qe:rule==1?true:(phase==0||rule==2?total[g]+EPS>=0.8*qe:true);
            const double floor=(apply_candidate_floors && rule!=0 && phase==0)
                ? (rule==1 ? 0.1 : 0.2)*qe : 0;
            if(!party_ok||votes[members[g][position[g]]]+EPS<floor)continue;
            if(best<0){best=g;continue;}
            const double a=total[g]*(qp[best]+extra[best]+1);
            const double b=total[best]*(qp[g]+extra[g]+1);
            if(a>b+1e-8 || (std::abs(a-b)<=1e-8 && (total[g]>total[best] ||
               (total[g]==total[best] && better(members[g][position[g]],members[best][position[best]])))))best=g;
        }
        if(best<0){
            if(phase==0 && rule!=0){phase=1;continue;}
            throw std::runtime_error("Insufficient candidates under selected seat rule");
        }
        elected[members[best][position[best]]]=1;++position[best];++extra[best];++filled;
    }
    return qe;
}
}

extern "C" {
const char* abm_error(){return last_error.c_str();}
void abm_threads(int n){
#ifdef _OPENMP
    omp_set_num_threads(std::max(1,n));
#else
    (void)n;
#endif
}
int abm_expected(int n,int p,int m,int steps,const int* party,const int* active,const double* features,
                 const double* spatial,const double* lag,const double* pm,const double* legenda,
                 const double* weights,const double* theta,double inertia,double social,double* out){
    try{Model model(n,p,m,steps,party,active,features,spatial,lag,pm,legenda,weights,theta,inertia,social);model.run(out,0,0,0,0);return 0;}
    catch(const std::exception& e){last_error=e.what();return -1;}
}
int abm_municipal_expected(int n,int p,int m,int steps,const int* party,const int* active,const double* features,
                 const double* spatial,const double* lag,const double* pm,const double* legenda,
                 const double* weights,const double* theta,double inertia,double social,double* out,double* local){
    try{
        std::fill(local,local+m*(n+p),0.0);
        Model model(n,p,m,steps,party,active,features,spatial,lag,pm,legenda,weights,theta,inertia,social);
        model.run(out,0,0,0,0,local);return 0;
    }catch(const std::exception& e){last_error=e.what();return -1;}
}
int abm_expected_jac(int n,int p,int m,int steps,const int* party,const int* active,const double* features,
                     const double* spatial,const double* lag,const double* pm,const double* legenda,
                     const double* weights,const double* theta,double inertia,double social,double* out,double* jac){
    try{Model model(n,p,m,steps,party,active,features,spatial,lag,pm,legenda,weights,theta,inertia,social);model.jacobian(out,jac);return 0;}
    catch(const std::exception& e){last_error=e.what();return -1;}
}
int abm_patterns_jac(int n,int p,int m,int steps,const int* party,const int* active,const double* features,
                     const double* spatial,const double* lag,const double* pm,const double* legenda,
                     const double* weights,const double* theta,double inertia,double social,
                     const double* observed,const double* observed_weights,double* out,double* jac,
                     double* local_loss,double* local_gradient,double* hhi,double* hhi_gradient,double* local_votes){
    try{
        Model model(n,p,m,steps,party,active,features,spatial,lag,pm,legenda,weights,theta,inertia,social);
        model.jacobian(out,jac,observed,observed_weights,local_loss,local_gradient,hhi,hhi_gradient,local_votes);
        return 0;
    }catch(const std::exception& e){last_error=e.what();return -1;}
}
int abm_batch(int n,int p,int m,int steps,const int* party,const int* active,const double* features,
              const double* spatial,const double* lag,const double* pm,const double* legenda,
              const double* weights,const double* theta,double inertia,double social,
              int agents,int reps,uint64_t seed,double sigma_c,double sigma_p,double* out){
    try{
        if(agents<1||reps<1||sigma_c<0||sigma_p<0)throw std::runtime_error("Invalid simulation options");
        Model model(n,p,m,steps,party,active,features,spatial,lag,pm,legenda,weights,theta,inertia,social);
        int failures=0;
#ifdef _OPENMP
#pragma omp parallel for schedule(static) reduction(+:failures)
#endif
        for(int r=0;r<reps;++r){
            try{model.run(out+r*(n+p),agents,seed+0x9e3779b97f4a7c15ULL*static_cast<uint64_t>(r+1),sigma_c,sigma_p);}
            catch(...){++failures;}
        }
        if(failures)throw std::runtime_error("A simulation replicate failed");
        return 0;
    }catch(const std::exception& e){last_error=e.what();return -1;}
}
int abm_allocate(int n,int p,int seats,int rule,const int* party,const int* active,const int* list,
                 const double* votes,const double* legenda,const double* ages,int* elected,double* qe){
    try{*qe=allocate_impl(n,p,seats,rule,party,active,list,votes,legenda,ages,elected);return 0;}
    catch(const std::exception& e){last_error=e.what();return -1;}
}
int abm_allocate_without_candidate_floors(int n,int p,int seats,int rule,const int* party,const int* active,
                 const int* list,const double* votes,const double* legenda,const double* ages,int* elected,double* qe){
    try{*qe=allocate_impl(n,p,seats,rule,party,active,list,votes,legenda,ages,elected,false);return 0;}
    catch(const std::exception& e){last_error=e.what();return -1;}
}
}
