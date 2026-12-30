#pragma once

namespace median {
// Shared by the GLSL 1.20 compatibility and instancing programs. Maps contain
// linear data. The ambient term is occluded separately from direct sunlight.
inline constexpr const char* pbrSource=R"glsl(
uniform bool pbrEnabled;
uniform float pbrNight, pbrRain;
uniform sampler2D pbrNormal, pbrORM;
uniform vec4 rvMaterial;
vec4 rvORM(vec2 coords){
    vec4 orm=texture2D(pbrORM,coords);
    orm.r=clamp(1.-(1.-orm.r)*rvMaterial.w,0.,1.);
    orm.g=clamp(orm.g+rvMaterial.y,0.,1.);
    orm.b=min(1.,orm.b*rvMaterial.z);
    return orm;
}

float pbrFifth(float x){float y=x*x;return x*y*y;}
vec3 pbrDirect(vec3 n,vec3 v,vec3 l,vec3 f0,float r){
    vec3 h=normalize(l+v);
    float vl=max(dot(v,h),0.0), nl=max(dot(n,l),0.0), nv=max(dot(n,v),.02);
    float nh=clamp(dot(n,h),0.0,1.0);
    float a2=r*r*r*r, d=1.0+(a2-1.0)*nh*nh;
    // GGX distribution and height-correlated Smith visibility.
    float vSmith=.5/max(.0001,nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
    return mix(f0,vec3(1.),pbrFifth(1.-vl))*(nl*vSmith*a2/(3.14159*d*d));
}

// Dominant axis projection for flat procedural geometry without artist UVs.
// World coordinates must be stable for the lifetime of the mesh.
vec2 pbrUV(vec3 p,vec3 n){
    vec3 a=abs(n);
    if(a.x>max(a.y,a.z))return p.zy;
    if(a.y>a.z)return p.xz;
    return p.xy;
}

// Compute the inverse UV Jacobian in the surface plane. Sign is preserved for
// mirrored triangles. A collapsed projection contributes no normal offset.
vec3 pbrBump(vec3 n,vec3 p,vec2 uv,vec2 xy){
    vec3 sx=cross(dFdy(p),n),sy=cross(n,dFdx(p));
    vec2 dx=dFdx(uv),dy=dFdy(uv);
    vec3 t=sx*dx.x+sy*dy.x,b=sx*dx.y+sy*dy.y;
    float scale=inversesqrt(max(max(dot(t,t),dot(b,b)),1.e-18));
    return normalize(n+(t*xy.x+b*xy.y)*scale*rvMaterial.x);
}

vec3 pbrProp(vec3 color,vec3 p,vec3 n,vec3 camera,float metal,float night,float rain){
    vec3 v=normalize(camera-p);
    if(dot(n,v)<0.)n=-n;
    vec2 uv=pbrUV(p,n)*.5;
    vec4 relief=texture2D(pbrNormal,uv);
    vec3 orm=rvORM(uv).rgb;
    n=pbrBump(n,p,uv,(relief.xy*2.-1.)*mix(.51,.16,metal));
    float m=metal*orm.b;
    float r=clamp(orm.g-.32*m-.17*rain,.25,.93);
    vec3 base=color*color*(.66+.72*relief.a);
    vec3 f0=mix(vec3(.04),base,m);
    vec3 sun=normalize(vec3(-.245,.126,-1.018));
    float day=(1.-night)*(1.-rain*.86);
    float horizon=.5+.5*reflect(-v,n).y;
    vec3 env=mix(vec3(.026,.033,.04),vec3(.21,.26,.33),horizon)*(1.-.67*night);
    vec3 sky=mix(f0,vec3(1.),pbrFifth(1.-max(dot(n,v),0.)))*env*(1.-r*.79);
    // Incoming face colour already carries district light and orientation.
    vec3 diffuse=base*(1.-m*.42)*(.91+.09*n.y+.21*day*max(dot(n,sun),0.));
    vec3 lit=(diffuse+sky)*orm.r+.20*day*min(pbrDirect(n,v,sun,f0,r),vec3(1.5));
    return sqrt(max(lit,vec3(0.)));
}
)glsl";
}
