#pragma once
#include <vector>
#include <array>
#include <algorithm>
#include <cmath>
#include <random>
struct V3 { double x=0,y=0,z=0; V3 operator+(V3 b)const{return {x+b.x,y+b.y,z+b.z};} V3 operator-(V3 b)const{return {x-b.x,y-b.y,z-b.z};} V3 operator*(double a)const{return {x*a,y*a,z*a};} V3& operator+=(V3 b){*this=*this+b;return *this;} double dot(V3 b)const{return x*b.x+y*b.y+z*b.z;} double norm()const{return std::sqrt(dot(*this));} };
class StellarHydro {
public:
 struct Cell { V3 pos,vel,B; double r=0,v=0,u=0,rho=0,p=0,T=0; int zone=0; std::array<double,8> x{}; };
 std::vector<Cell> cells; double dm=0,elapsed=0,nuclearEnergy=0,core=0,h=1,initialR=1,field=0.01,turbulence=.08;
 static constexpr double pi=3.141592653589793,G=6.67430e-11,ms=1.98847e30,gamma=5.0/3.0,mu0=1.25663706212e-6;
 void start(int n,double mass,double coreMass,double radius,bool explosion){ n=std::max(16,n);cells.assign(n,{});core=coreMass*ms;dm=std::max(.001,mass-coreMass)*ms/n;elapsed=nuclearEnergy=0;initialR=std::max(radius*6.957e8,1e7);h=initialR*2/std::cbrt(n);std::mt19937 gen(42);std::normal_distribution<double> noise(0,1);double speed=explosion?std::sqrt(2e44/(dm*n)):0;for(int i=0;i<n;++i){auto& c=cells[i];double f=(i+.5)/n,z=1-2*f,a=i*2.3999632297,r=initialR*std::cbrt(f);c.pos={r*std::sqrt(1-z*z)*std::cos(a),r*std::sqrt(1-z*z)*std::sin(a),r*z};c.vel=c.pos*(speed/initialR)+V3{noise(gen),noise(gen),noise(gen)}*(speed*turbulence);c.B={-field*c.pos.y/initialR,field*c.pos.x/initialR,0};c.u=(explosion?1e13:1e11)*(1.1-f);c.zone=f<.18?0:f<.6?1:2;c.x=c.zone==0?std::array<double,8>{0,0,0,.1,.35,.25,0,.3}:c.zone==1?std::array<double,8>{0,.1,.15,.65,.1,0,0,0}:std::array<double,8>{.65,.35,0,0,0,0,0,0};}state();}
 double W(double r)const{double q=r/h;return q<1?315/(64*pi*h*h*h)*std::pow(1-q*q,3):0;}
 V3 grad(V3 d)const{double q=d.norm()/h;return q<1?d*(-945/(32*pi*std::pow(h,5))*std::pow(1-q*q,2)):V3{};}
 void state(){for(auto& c:cells){c.r=c.pos.norm();c.v=c.vel.norm();c.rho=0;for(auto& b:cells)c.rho+=dm*W((c.pos-b.pos).norm());c.p=(gamma-1)*c.rho*c.u;double inv=0;constexpr double A[]={1,4,12,16,28,56,56,56},Z[]={1,2,6,8,14,28,27,26};for(int k=0;k<8;++k)inv+=c.x[k]*(1+Z[k])/A[k];c.T=(gamma-1)*c.u*1.660539e-27/(1.380649e-23*std::max(inv,.01));}}
 void burn(Cell& c,double dt){ // reduced effective network, not measured reaction rates
  auto reaction=[&](int a,int b,double rate,double q){double d=c.x[a]*(-std::expm1(-std::min(rate*dt,100.0))); c.x[a]-=d;c.x[b]+=d;c.u+=d*q;nuclearEnergy+=dm*d*q;};
  double t=c.T/1e9, d=c.rho/1e6;
  if(t>.015)reaction(0,1,1e-12*d*std::pow(std::min(t/.015,10.0),4),6.3e14);
  if(t>.1)reaction(1,2,1e-7*d*d*std::pow(std::min(t/.2,10.0),5),5.8e13);
  if(t>.6)reaction(2,3,1e-5*d*std::pow(std::min(t,5.0),5),3e13);
  if(t>1.5)reaction(3,4,1e-4*d*std::pow(std::min(t,5.0),5),4e13);
  if(t>3)reaction(4,5,1e-3*d*std::pow(std::min(t,5.0),4),2e13);
  reaction(5,6,1/(8.76*86400),3e12); reaction(6,7,1/(111.4*86400),6e12);
 }
 void advance(double requested){if(cells.empty())return;for(int step=0;step<12&&requested>0;++step){double extent=initialR;for(auto& c:cells)extent=std::max(extent,c.pos.norm());h=extent*2/std::cbrt(cells.size());state();double dt=requested;for(auto& c:cells)dt=std::min(dt,.15*h/(c.v+std::sqrt(gamma*(gamma-1)*c.u+c.B.dot(c.B)/(mu0*c.rho))+1));if(dt<1e-10)break;std::vector<V3> acc(cells.size()),db(cells.size());std::vector<double> du(cells.size());for(size_t i=0;i<cells.size();++i){auto& a=cells[i];acc[i]=a.pos*(-G*core/std::pow(a.r*a.r+h*h*.04,1.5));for(size_t j=0;j<cells.size();++j){if(i==j)continue;auto& b=cells[j];V3 d=a.pos-b.pos,g=grad(d),dv=a.vel-b.vel;double r=d.norm();acc[i]+=d*(-G*dm/std::pow(r*r+h*h*.04,1.5));double va=dv.dot(d),vis=va<0?-h*va/(r*r+.01*h*h):0;double visc=(std::sqrt(gamma*(gamma-1)*a.u)*vis+2*vis*vis)/(.5*(a.rho+b.rho));double p=a.p/(a.rho*a.rho)+b.p/(b.rho*b.rho)+visc;acc[i]+=g*(-dm*p);du[i]+= .5*dm*p*dv.dot(g); // Maxwell stress and ideal induction, approximate SPH
 for(auto* c:{&a,&b})acc[i]+=(c->B*(c->B.dot(g))-g*(.5*c->B.dot(c->B)))*(dm/(mu0*c->rho*c->rho));db[i]+=(dv*(-a.B.dot(g))+a.B*dv.dot(g))*(dm/a.rho);
 }}for(size_t i=0;i<cells.size();++i){auto& c=cells[i];c.vel+=acc[i]*dt;c.pos+=c.vel*dt;c.B+=db[i]*dt;c.u=std::max(1.0,c.u+du[i]*dt);burn(c,dt);}elapsed+=dt;requested-=dt;}state();}
};
