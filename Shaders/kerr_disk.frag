#version 330 core
in vec2 TexCoords;
out vec4 FragColor;
uniform vec3 cameraPosition;
uniform vec3 blackHolePosition;
uniform float blackHoleMass;
uniform float spinParameter;
uniform float iscoRadius;
uniform float diskOuterRadius;
uniform float diskMapExtent;
uniform float diskTemperatureScale;
uniform mat4 viewInverse;
uniform mat4 projInverse;
uniform vec2 screenSize;
uniform vec3 diskNormal;
uniform vec3 diskRadial;
uniform vec3 diskTangent;
uniform sampler2D hdrMap;
uniform sampler2D diskDustMap;
uniform sampler1D diskFluxMap;

struct KerrState {
    float r;
    float vr;
    float theta;
    float vtheta;
    float phi;
};

struct KerrDerivative {
    float dr;
    float dvr;
    float dtheta;
    float dvtheta;
    float dphi;
};

KerrDerivative kerrDerivative(KerrState s, float E, float L, float Q, float M, float a) {
    float r = max(s.r, 1.0001 * (M + sqrt(max(M * M - a * a, 0.0))));
    float sinTheta = max(abs(sin(s.theta)), 0.0001);
    float cosTheta = cos(s.theta);
    float delta = max(r * r - 2.0 * M * r + a * a, 0.000001);
    float P = E * (r * r + a * a) - a * L;
    float K = Q + (L - a * E) * (L - a * E);
    float radialDerivative = 4.0 * E * r * P - 2.0 * (r - M) * K;
    float polarDerivative = -2.0 * a * a * E * E * sinTheta * cosTheta + 2.0 * L * L * cosTheta / (sinTheta * sinTheta * sinTheta);
    float azimuthDerivative = a * P / delta + L / (sinTheta * sinTheta) - a * E;
    KerrDerivative result;
    result.dr = s.vr;
    result.dvr = 0.5 * radialDerivative;
    result.dtheta = s.vtheta;
    result.dvtheta = 0.5 * polarDerivative;
    result.dphi = azimuthDerivative;
    return result;
}

KerrState offsetKerrState(KerrState s, KerrDerivative d, float amount) {
    KerrState result;
    result.r = s.r + d.dr * amount;
    result.vr = s.vr + d.dvr * amount;
    result.theta = s.theta + d.dtheta * amount;
    result.vtheta = s.vtheta + d.dvtheta * amount;
    result.phi = s.phi + d.dphi * amount;
    return result;
}

float radialPotential(float r, float E, float L, float Q, float M, float a) {
    float delta = r * r - 2.0 * M * r + a * a;
    float P = E * (r * r + a * a) - a * L;
    return P * P - delta * (Q + (L - a * E) * (L - a * E));
}

vec2 dirToUV(vec3 direction) {
    const float PI = 3.14159265359;
    float u = 0.5 + atan(direction.z, direction.x) / (2.0 * PI);
    float v = 0.5 - asin(clamp(direction.y, -1.0, 1.0)) / PI;
    return vec2(u, v);
}

vec3 planckSpectrum(float temperature) {
    vec3 wavelengths = vec3(0.65, 0.55, 0.46);
    float referenceTemperature = 6500.0;
    vec3 x = vec3(14387.77) / (wavelengths * max(temperature, 100.0));
    vec3 xReference = vec3(14387.77) / (wavelengths * referenceTemperature);
    vec3 numerator = exp(min(xReference, vec3(80.0))) - vec3(1.0);
    vec3 denominator = max(exp(min(x, vec3(80.0))) - vec3(1.0), vec3(0.000001));
    return numerator / denominator;
}

uniform int stellarStage;
uniform float neutronAge;
uniform float lifeAge;
uniform int pulsarBeams;
uniform float pulsarPhase, pulsarTilt, pulsarOpening, pulsarIntensity;
uniform float stellarRadius, stellarAge, stellarTime;
uniform vec3 stellarColor;
uniform float collapseProgress, collapseStartRadius;
uniform int collapseFromExplosion;
uniform int accretionDisk;
uniform float collapseTemperature;
uniform vec3 ejectaColor[3];
uniform float ejectaSpeed[3], ejectaGlow[3];

float starNoise(vec3 p) {
    return sin(p.x+sin(p.y*1.7))*sin(p.y+sin(p.z*1.3))*sin(p.z+sin(p.x*1.9));
}
float hash3(vec3 p) { return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453); }
float stellarNoise3(vec3 p) {
    vec3 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
    return mix(mix(mix(hash3(i),hash3(i+vec3(1,0,0)),f.x),mix(hash3(i+vec3(0,1,0)),hash3(i+vec3(1,1,0)),f.x),f.y),mix(mix(hash3(i+vec3(0,0,1)),hash3(i+vec3(1,0,1)),f.x),mix(hash3(i+vec3(0,1,1)),hash3(i+vec3(1,1,1)),f.x),f.y),f.z);
}
float fbm(vec3 p) { float v=0.0,a=0.5; for(int i=0;i<4;++i){v+=a*stellarNoise3(p);p=p*2.03+vec3(13.7);a*=0.5;}return v; }
vec3 cloud(vec3 bg,vec3 o,vec3 ray,float t,float extent,bool planetary) {
    float d=extent*extent-dot(o,o)+t*t; if(d<=0.0)return bg;
    float lo=max(0.0,t-sqrt(d)),hi=t+sqrt(d); if(hi<=lo)return bg;
    float ds=(hi-lo)/48.0, trans=1.0; vec3 light=vec3(0);
    for(int i=0;i<48;++i){
        vec3 q=(o+ray*(lo+(float(i)+0.5)*ds))/extent;
        float r=length(q), n=fbm(q*5.0+vec3(0,stellarTime*0.025,0));
        float shape=planetary?exp(-pow((length(q*vec3(1.0,0.65,1.0))-0.72)/0.12,2.0)):exp(-r*r*3.0);
        float density=shape*pow(max(n-0.23,0.0),1.4)*3.5;
        vec3 col=mix(vec3(0.55,0.045,0.09),vec3(0.08,0.65,0.85),smoothstep(0.35,0.7,n));
        float opacity=1.0-exp(-density*ds/extent*3.0);
        light+=trans*opacity*col*(planetary?2.2:0.65); trans*=1.0-opacity;
    } return bg*trans+light;
}
vec3 renderStar(vec3 ray) {
    vec3 bg = texture(hdrMap, dirToUV(ray)).rgb;
    vec3 o = cameraPosition-blackHolePosition;
    float t = -dot(o,ray);
    float b = length(o+max(t,0.0)*ray);
    float R = stellarRadius;
    if(stellarStage==7) return cloud(bg,o,ray,t,12.0,false);
    if(stellarStage==8) { bg=cloud(bg,o,ray,t,mix(11.0,5.0,clamp(lifeAge/8.0,0.0,1.0)),false); R=mix(0.35,2.5,smoothstep(0.0,8.0,lifeAge)); }
    if(stellarStage==11) { bg=cloud(bg,o,ray,t,5.0+lifeAge*0.65,true); R=mix(2.0,0.8,smoothstep(0.0,4.0,lifeAge)); }
    if (stellarStage == 1 || (stellarStage == 5 && collapseFromExplosion != 0)) {
        for(int zone=0;zone<3;++zone) {
        float shell = R*(0.35+0.30*float(zone))+stellarAge*2.4*ejectaSpeed[zone];
        float outer = shell*1.15;
        float inner = shell*0.78;
        if (b < outer) {
            float a = sqrt(max(outer*outer-b*b,0.0));
            float z = sqrt(max(inner*inner-b*b,0.0));
            float nearT=max(0.0,t-a), farT=max(0.0,t+a);
            float path=max(0.0,farT-nearT-max(0.0,min(farT,t+z)-max(nearT,t-z)));
            vec3 q=o+ray*max(0.0,t-a);
            float filaments=0.15+1.6*pow(fbm(q/max(shell,0.1)*13.0),2.0);
            bg += ejectaColor[zone]*path/max(shell,0.1)*filaments*ejectaGlow[zone];
        }
        }
        R *= exp(-stellarAge*2.0);
    }
    float emission = 1.0;
    vec3 surfaceColor = stellarStage==8 ? vec3(1.0,0.48,0.15) : stellarStage==11 ? vec3(0.68,0.85,1.0) : stellarColor;
    if (stellarStage == 5) {
        float p = collapseProgress;
        R = mix(collapseStartRadius, 0.025, smoothstep(0.0,0.65,p));
        emission = (1.0 + 2.0*sin(3.14159*clamp(p/0.55,0.0,1.0))) * (1.0-smoothstep(0.32,0.65,p));
        surfaceColor = mix(stellarColor, vec3(1.0,0.23,0.055), smoothstep(0.18,0.6,p));
    }
    bool neutron = stellarStage == 4 || stellarStage == 6;
    vec3 axis = vec3(sin(pulsarTilt)*cos(pulsarPhase), cos(pulsarTilt), sin(pulsarTilt)*sin(pulsarPhase));
    if (neutron) {
        float p = clamp(neutronAge/5.0,0.0,1.0);
        R = mix(0.95,0.45,smoothstep(0.0,1.0,p));
        emission = 2.5 + 5.0*exp(-neutronAge*0.7);
        surfaceColor = vec3(0.67,0.82,1.0);
    }
    float disc=R*R-dot(o,o)+t*t;
    if (disc>=0.0 && t+sqrt(disc)>0.0) {
        float hit=t-sqrt(disc);
        if(hit<0.0) hit=t+sqrt(disc);
        vec3 n=normalize(o+ray*hit);
        float mu=abs(dot(n,ray));
        float gran=0.68+0.55*fbm(n*28.0+vec3(stellarTime*0.12));
        float lanes=smoothstep(0.24,0.43,stellarNoise3(n*48.0+vec3(stellarTime*0.08)));
        float spots=smoothstep(0.70,0.84,fbm(n*5.0+vec3(stellarTime*0.035)));
        if(!neutron) gran*=mix(0.65,1.15,lanes)*(1.0-0.65*spots);
        float cap = neutron ? smoothstep(cos(0.35),cos(0.12),abs(dot(n,axis))) : 0.0;
        float hot = 1.0+3.0*cap;
        bg=surfaceColor*(0.55+0.45*mu)*gran*1.5*emission*hot;
    } else if(t>0.0) {
        bg+=surfaceColor*emission*0.22*exp(-max(b-R,0.0)/max(R*0.12,0.01));
    }
    // Optically thin, false-color magnetosphere. Integrate only foreground
    // emission when the ray intersects the opaque stellar surface.
    if (neutron && pulsarBeams != 0) {
        float extent = 10.0;
        float d2 = extent*extent-dot(o,o)+t*t;
        if (d2 > 0.0) {
            float lo = max(0.0,t-sqrt(d2));
            float hi = t+sqrt(d2);
            if (disc >= 0.0 && t-sqrt(disc)>0.0) hi=min(hi,t-sqrt(disc));
            float ds=max(hi-lo,0.0)/64.0;
            vec3 glow=vec3(0.0);
            for(int i=0;i<64;++i) {
                vec3 q=o+ray*(lo+(float(i)+0.5)*ds);
                float r=length(q);
                if(r<=R || r>=extent) continue;
                vec3 n=q/r;
                float mu=abs(dot(n,axis));
                float theta=acos(clamp(mu,0.0,1.0));
                float opening=pulsarOpening*sqrt(clamp(r/R,1.0,4.0));
                float cone=exp(-pow((theta-opening)/(0.035+opening*0.24),2.0));
                float core=exp(-pow(theta/max(opening*0.48,0.025),2.0));
                vec3 B=normalize(3.0*n*dot(n,axis)-axis);
                float beaming=pow(abs(dot(B,-ray)),18.0);
                float fade=smoothstep(R,R*1.6,r)*(1.0-smoothstep(6.0,extent,r));
                float density=pow(R/r,1.25)*fade;
                glow+=density*(cone+0.35*core)*(vec3(0.12,0.32,0.85)*0.22+vec3(0.48,0.75,1.0)*beaming*3.0)*ds;
            }
            bg+=glow*pulsarIntensity*smoothstep(0.0,2.0,neutronAge);
        }
    }
    return bg;
}

void main() {
    vec2 ndc = (gl_FragCoord.xy / screenSize) * 2.0 - 1.0;
    vec4 rayClip = vec4(ndc, -1.0, 1.0);
    vec4 rayView = projInverse * rayClip;
    rayView = vec4(rayView.xy, -1.0, 0.0);
    vec3 rayWorld = normalize((viewInverse * rayView).xyz);

    if (stellarStage != 2 && stellarStage != 5) {
        FragColor = vec4(renderStar(rayWorld),1.0);
        return;
    }
    float M = blackHoleMass;
    float a = stellarStage == 5 ? 0.0 : spinParameter;
    float rPlus = M + sqrt(max(M * M - a * a, 0.0));
    vec3 cameraLocal = vec3(
        dot(cameraPosition - blackHolePosition, diskRadial),
        dot(cameraPosition - blackHolePosition, diskTangent),
        dot(cameraPosition - blackHolePosition, diskNormal)
    );
    vec3 rayLocal = normalize(vec3(
        dot(rayWorld, diskRadial),
        dot(rayWorld, diskTangent),
        dot(rayWorld, diskNormal)
    ));

    float cartesianRadius2 = dot(cameraLocal, cameraLocal);
    float radialTerm = cartesianRadius2 - a * a;
    float r0Squared = 0.5 * (radialTerm + sqrt(radialTerm * radialTerm + 4.0 * a * a * cameraLocal.z * cameraLocal.z));
    float r0 = sqrt(max(r0Squared, rPlus * rPlus * 1.01));
    float theta0 = acos(clamp(cameraLocal.z / r0, -1.0, 1.0));
    float phi0 = atan(cameraLocal.y, cameraLocal.x);
    float sinTheta0 = max(abs(sin(theta0)), 0.0001);
    float cosTheta0 = cos(theta0);
    vec3 eRadial0 = vec3(sinTheta0 * cos(phi0), sinTheta0 * sin(phi0), cosTheta0);
    vec3 eTheta0 = vec3(cosTheta0 * cos(phi0), cosTheta0 * sin(phi0), -sinTheta0);
    vec3 ePhi0 = vec3(-sin(phi0), cos(phi0), 0.0);
    float nRadial = dot(rayLocal, eRadial0);
    float nTheta = dot(rayLocal, eTheta0);
    float nPhi = dot(rayLocal, ePhi0);

    float sigma0 = r0 * r0 + a * a * cosTheta0 * cosTheta0;
    float delta0 = max(r0 * r0 - 2.0 * M * r0 + a * a, 0.000001);
    float sin2 = sinTheta0 * sinTheta0;
    float A0 = (r0 * r0 + a * a) * (r0 * r0 + a * a) - a * a * delta0 * sin2;
    float lapse = sqrt(max(sigma0 * delta0 / A0, 0.000001));
    float frameDragging = 2.0 * M * a * r0 / A0;
    float sqrtGPhiPhi = sqrt(max(A0 * sin2 / sigma0, 0.000001));
    nRadial *= sqrt(sigma0 / delta0);
    nTheta *= sqrt(sigma0) / r0;
    nPhi *= sqrt(A0 / sigma0) / r0;
    float directionNorm = max(length(vec3(nRadial, nTheta, nPhi)), 0.000001);
    nRadial /= directionNorm;
    nTheta /= directionNorm;
    nPhi /= directionNorm;
    float L = sqrtGPhiPhi * nPhi;
    float pt = -lapse - frameDragging * L;
    float E = -pt;
    float pTheta = sqrt(sigma0) * nTheta;
    float Q = pTheta * pTheta + cosTheta0 * cosTheta0 * (L * L / sin2 - a * a * E * E);

    KerrState state;
    state.r = r0;
    state.vr = sqrt(sigma0 * delta0) * nRadial;
    state.theta = theta0;
    state.vtheta = sqrt(sigma0) * nTheta;
    state.phi = phi0;

    vec3 diskRadiance = vec3(0.0);
    vec3 transmittance = vec3(1.0);
    // Quasi-static Schwarzschild exterior, radial free fall from rest.
    float startR = collapseStartRadius * M;
    float endR = 2.0 * M * (1.0 + 0.0005);
    float p = clamp(collapseProgress, 0.0, 1.0);
    float surfaceR = 2.0*M + (startR-2.0*M)*exp(log((endR-2.0*M)/(startR-2.0*M))*p);
    float fallEnergy = sqrt(max(1.0-2.0*M/startR,0.0001));
    bool captured = false;
    bool escaped = false;
    const float PI = 3.14159265359;

    for (int i = 0; i < 520; ++i) {
        if (stellarStage == 5 && state.r <= surfaceR && r0 > surfaceR) {
            float f = max(1.0-2.0*M/surfaceR,0.000001);
            float v = sqrt(clamp(1.0-f/(fallEnergy*fallEnergy),0.0,0.999999));
            float impact = sqrt(max(Q+L*L,0.0))/max(E,0.00001);
            float mu = sqrt(clamp(1.0-impact*impact*f/(surfaceR*surfaceR),0.0,1.0));
            float shift = f/(fallEnergy*(1.0+v*mu));
            float temp = collapseTemperature*pow(startR/surfaceR,0.5)*shift;
            diskRadiance += transmittance * min(planckSpectrum(temp),vec3(12.0)) * (0.55+0.45*mu);
            captured = true;
            break;
        }
        if (state.r <= rPlus * 1.0015) {
            captured = true;
            break;
        }
        if (state.r >= 60.0 * M && state.vr > 0.0) {
            escaped = true;
            break;
        }

        KerrDerivative k1 = kerrDerivative(state, E, L, Q, M, a);
        float radialRate = max(abs(k1.dr), 1.0);
        float angularRate = max(max(abs(k1.dtheta), abs(k1.dphi)), 0.1);
        float radialStep = 0.25 * M / radialRate;
        float angularStep = 0.045 / angularRate;
        float stepSize = clamp(min(radialStep, angularStep), 0.000001, 0.03 * M);
        if (state.vr < 0.0) {
            stepSize = min(stepSize, 0.15 * (state.r - rPlus) / max(-state.vr, 0.001));
        }

        KerrDerivative k2 = kerrDerivative(offsetKerrState(state, k1, 0.5 * stepSize), E, L, Q, M, a);
        KerrDerivative k3 = kerrDerivative(offsetKerrState(state, k2, 0.5 * stepSize), E, L, Q, M, a);
        KerrDerivative k4 = kerrDerivative(offsetKerrState(state, k3, stepSize), E, L, Q, M, a);
        KerrState middle = offsetKerrState(state, k1, 0.5 * stepSize);

        float r = middle.r;
        float theta = clamp(middle.theta, 0.0001, PI - 0.0001);
        float sinTheta = max(abs(sin(theta)), 0.0001);
        float cosTheta = cos(theta);
        float sigma = r * r + a * a * cosTheta * cosTheta;
        float diskRadius = r;
        float diskX = sqrt(r * r + a * a) * sinTheta * cos(middle.phi);
        float diskY = sqrt(r * r + a * a) * sinTheta * sin(middle.phi);
        float diskHeight = r * cosTheta;

        if (stellarStage == 2 && accretionDisk != 0 && diskRadius > iscoRadius && diskRadius < diskOuterRadius) {
            float halfThickness = max(0.045 * r, 0.025 * M);
            float verticalProfile = exp(-0.5 * pow(diskHeight / halfThickness, 2.0));
            float radialMask = smoothstep(iscoRadius, iscoRadius + 0.12 * M, diskRadius) * (1.0 - smoothstep(diskOuterRadius - 1.0 * M, diskOuterRadius, diskRadius));
            vec2 diskUV = vec2(diskX, diskY) / (2.0 * diskMapExtent) + 0.5;
            vec3 dust = texture(diskDustMap, diskUV).rgb;
            float dustDensity = clamp(max(max(dust.r, dust.g), dust.b) * 1.8, 0.0, 1.5);
            float clumpFactor = 0.68 + 0.52 * dustDensity;
            float radialDensity = pow(max(diskRadius / iscoRadius, 1.0), -0.75);
            float density = 4.8 * radialDensity * verticalProfile * clumpFactor;

            float flux = max(texture(diskFluxMap, clamp((diskRadius - iscoRadius) / max(diskOuterRadius - iscoRadius, 0.001), 0.0, 1.0)).r, 0.0);
            float effectiveTemperature = diskTemperatureScale * pow(flux, 0.25);
            float colorTemperature = 1.18 * effectiveTemperature;

            float x = diskRadius / M;
            float aStar = a / M;
            float sqrtX = sqrt(max(x, 0.001));
            float x32 = x * sqrtX;
            float circularDenominator = x32 - 3.0 * sqrtX + 2.0 * aStar;
            if (circularDenominator > 0.0001 && colorTemperature > 100.0) {
                float uTime = (x32 + aStar) / (pow(x, 0.75) * sqrt(circularDenominator));
                float omega = sqrt(M) / (pow(diskRadius, 1.5) + a * sqrt(M));
                float emitterEnergy = max(-uTime * (pt + omega * L), 0.0001);
                float redshift = clamp(1.0 / emitterEnergy, 0.03, 8.0);
                float observedTemperature = colorTemperature * redshift;

                vec3 wavelengths = vec3(0.65, 0.55, 0.46);
                vec3 emittedWavelengths = wavelengths * redshift;
                vec3 xFrequency = vec3(14387.77) / max(emittedWavelengths * colorTemperature, vec3(0.001));
                vec3 stimulatedEmission = vec3(1.0) - exp(-min(xFrequency, vec3(80.0)));
                float referenceStimulated = 1.0 - exp(-14387.77 / (0.55 * 6500.0));
                vec3 alphaFreeFree = 0.38 * density * density * pow(max(colorTemperature / 6500.0, 0.05), -0.5)
                    * pow(emittedWavelengths / 0.55, vec3(3.0)) * stimulatedEmission / referenceStimulated;
                float pathLength = emitterEnergy * sigma * stepSize;
                vec3 opticalDepth = alphaFreeFree * pathLength * radialMask;
                vec3 attenuation = exp(-min(opticalDepth, vec3(50.0)));
                vec3 segmentAlpha = vec3(1.0) - attenuation;
                vec3 sourceFunction = planckSpectrum(observedTemperature);
                diskRadiance += transmittance * sourceFunction * segmentAlpha;
                transmittance *= attenuation;
            }
        }

        state.r += (stepSize / 6.0) * (k1.dr + 2.0 * k2.dr + 2.0 * k3.dr + k4.dr);
        state.vr += (stepSize / 6.0) * (k1.dvr + 2.0 * k2.dvr + 2.0 * k3.dvr + k4.dvr);
        state.theta += (stepSize / 6.0) * (k1.dtheta + 2.0 * k2.dtheta + 2.0 * k3.dtheta + k4.dtheta);
        state.vtheta += (stepSize / 6.0) * (k1.dvtheta + 2.0 * k2.dvtheta + 2.0 * k3.dvtheta + k4.dvtheta);
        state.phi += (stepSize / 6.0) * (k1.dphi + 2.0 * k2.dphi + 2.0 * k3.dphi + k4.dphi);

        if (state.theta < 0.0) {
            state.theta = -state.theta;
            state.vtheta = -state.vtheta;
        }
        if (state.theta > PI) {
            state.theta = 2.0 * PI - state.theta;
            state.vtheta = -state.vtheta;
        }
        state.theta = clamp(state.theta, 0.0001, PI - 0.0001);

        if (max(max(transmittance.r, transmittance.g), transmittance.b) < 0.008) {
            break;
        }
    }

    if (!captured && !escaped && state.vr > 0.0) {
        escaped = true;
    }

    vec3 background = vec3(0.0);
    if (escaped && !captured) {
        float sinTheta = sin(state.theta);
        vec3 asymptoticKerrDirection = normalize(vec3(
            sinTheta * cos(state.phi),
            sinTheta * sin(state.phi),
            cos(state.theta)
        ));
        vec3 asymptoticWorldDirection = normalize(
            asymptoticKerrDirection.x * diskRadial +
            asymptoticKerrDirection.y * diskTangent +
            asymptoticKerrDirection.z * diskNormal
        );
        background = texture(hdrMap, dirToUV(asymptoticWorldDirection)).rgb;
    }

    vec3 finalColor = diskRadiance + transmittance * background;
    FragColor = vec4(finalColor, 1.0);
}
