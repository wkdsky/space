// The V2 source path supplied via -I is frozen. No V3 mask or paint function is loaded.
#include "triton_reflectance.cpp"
extern "C" void frozenIce(const double *xyz, int n, double *output) {
    for (int i=0;i<n;i++) {
        V raw={xyz[3*i],xyz[3*i+1],xyz[3*i+2]};
        V u=raw*(1./sqrt(dot(raw,raw))),p=u*420.,q=basis(p);
        double lat=asin(std::clamp(u.z,-1.,1.))*57.2957795130823,lon=atan2(u.y,u.x);
        double bed=field(q,32,812),district=field(p,89,214);
        double e=cap_edge(lon)+1.35*(bed-.5);
        double wid=2.45+2.25*(.40+.60*cos(2*lon-.9))+1.10*district;
        output[i]=1.-smooth(e-wid,e+wid,lat);
    }
}
