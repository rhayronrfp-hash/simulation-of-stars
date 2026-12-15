#pragma once
#include <array>
#include <cmath>
#include <algorithm>

// Modelo de ejecta homologa em zonas; massas em M_sun, tempo em dias.
// Nao resolve hidrodinamica nem rede de reacoes nucleares.
class Supernova {
public:
    enum Species { H, He, C, O, Si, Ni56, Co56, Fe56, Count };
    inline static constexpr const char* names[Count] = {"H", "He", "C", "O", "Si", "Ni-56", "Co-56", "Fe-56"};
    inline static constexpr double atomicMass[Count] = {1,4,12,16,28,56,56,56};
    inline static constexpr double charge[Count] = {1,2,6,8,14,28,27,26};
    struct Zone { double mass, velocity, temperature, density, electrons, opacity; std::array<double,Count> fraction; };
    std::array<Zone,3> zones{};
    double days=0, luminosity=0, neutrinoLuminosity=0, photonRate=0, ejectaMass=0;
    double energy=1e44;
    bool active=false;
    void start(double mass, double core) {
        active=true; ejectaMass=std::max(0.01,mass-core); days=0;
        energy=1e44;
        const double v=std::sqrt(2*energy/(ejectaMass*1.98847e30));
        zones = {{ {ejectaMass*.18,v*.5,0,0,0,0,{0,0,0,.10,.35,.25,0,.30}},
                   {ejectaMass*.42,v*.9,0,0,0,0,{0,.10,.15,.65,.10,0,0,0}},
                   {ejectaMass*.40,v*1.23,0,0,0,0,{.65,.35,0,0,0,0,0,0}} }};
        update(0);
    }
    void update(double ageDays) {
        if(!active) return;
        days=std::max(0.0,ageDays);
        const double t=(days+.1)*86400, pi=3.141592653589793;
        const double ni=std::exp(-days/8.76), co=111.4/(111.4-8.76)*(std::exp(-days/111.4)-ni);
        zones[0].fraction[Ni56]=.25*ni; zones[0].fraction[Co56]=.25*co;
        zones[0].fraction[Fe56]=.30+.25*std::max(0.0,1-ni-co);
        luminosity=0; photonRate=0;
        for(auto& z:zones) {
            double ye=0; for(int i=0;i<Count;++i) ye+=z.fraction[i]*charge[i]/atomicMass[i];
            const double r=z.velocity*t, volume=4*pi*r*r*r*.25;
            z.density=z.mass*1.98847e30/volume;
            z.electrons=z.density*ye/1.660539e-27;
            z.opacity=.0398*ye; // espalhamento Thomson, ionizacao completa
            const double column=z.mass*1.98847e30/(4*pi*r*r);
            const double deposition=-std::expm1(-.003*column);
            const double heat=z.mass*1.98847e30*(z.fraction[Ni56]*3.9e6+z.fraction[Co56]*6.8e5)*deposition;
            const double shock=energy*(z.mass/ejectaMass)*1e-5/86400*std::exp(-days/8);
            const double diffusion=std::sqrt(2*z.opacity*z.mass*1.98847e30/(13.8*299792458*z.velocity));
            const double light=(heat+shock)*(-std::expm1(-t*t/(diffusion*diffusion)));
            z.temperature=std::max(100.0,std::pow(light/(4*pi*r*r*5.670374419e-8),.25));
            luminosity+=light; photonRate+=light/(2.701*1.380649e-23*z.temperature);
        }
        // Pulso de neutrinos de colapso: escala ilustrativa, nao visivel.
        neutrinoLuminosity=3e45*std::exp(-days*86400/3.0);
    }
};
