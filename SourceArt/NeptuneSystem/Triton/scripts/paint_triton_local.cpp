// Physical-domain albedo repair. V2's world-space field and coastline functions are reused verbatim.
#include "triton_reflectance.cpp"
struct PaletteSample { V color; double weight; bool protectedIce; };
struct Pass {V center,axis;};
struct Region {V inlet, pad, east, west; std::vector<Pass> saddles; std::vector<V> route;};
double arc_distance(V a,V b){return 420.*acos(std::min(1.,std::max(-1.,dot(a,b))));}
double to_walkway(V p,const std::vector<V>& route) {
 double best=1e20;
 for(unsigned j=1;j<route.size();j++){
  V s=route[j-1],e=route[j]-s;
  V delta=p-(s+e*unit(dot(p-s,e)/dot(e,e)));
  best=std::min(best,dot(delta,delta));
 }
 return 420.*sqrt(best);
}
PaletteSample pigment(V m,V h,const Region& land) {
 double radius=sqrt(dot(m,m));V u=m*(1/radius),p=u*420.,q=basis(p);
 double lat=asin(std::min(1.,std::max(-1.,u.z)))*57.2957795130823;
 double ice=0.;
 if(lat<1.) {
  // Same continuous V2 ice mixture before final RGB compositing. Protect the entire optical contact.
  double lon=atan2(u.y,u.x),bed=field(q,32,812),district=field(p,89,214);
  double edge=cap_edge(lon)+1.35*(bed-.5);
  double width=2.45+2.25*(.40+.60*cos(2*lon-.9))+1.10*district;
  ice=1.-smooth(edge-width,edge+width,lat);
 }
 bool locked=lat<=-18. || ice>=.15;
 if(locked)return {{0,0,0},0,true};
 double de=dist(u,land.east),dw=dist(u,land.west),db=dist(u,land.inlet),dp=dist(u,land.pad);
 bool entrance=db<54.||dp<49.||(db<126.&&dp<126.);
 double cluster=std::max(1.-smooth(68.,79.,de),1.-smooth(40.,48.,dw));
 if(!entrance && cluster<=0)return {{0,0,0},0,false};
 double zone=0.,corridor=0.;
 if(entrance){
  double ds=to_walkway(u,land.route);
  corridor=1.-smooth(13.,25.,ds);
  zone=std::max({1.-smooth(43.,53.,db),1.-smooth(34.,41.,dp),corridor});
 }
 if(std::max(zone,cluster)<=0.)return {{0,0,0},0,false};
 // Sedimentary bodies use unlit Cartesian reflectance fields at metre scales. No normals or viewing vector enter the colour.
 double province=field(q,22.,303),shale=field({q.x*.75+q.y*.2,q.y*1.08,q.z*.82},12.,418);
 double mineral=tabular({q.y*.15+.03*q.z,q.z*.20-q.x*.03,q.x*.12},765);
 double plate=smooth(.35,.65,.67*mineral+.33*shale);
 double body=.62*province+.38*shale;
 double mott=(plate-.5)*1.12+(body-.5)*.72;
 // Filled, angular rock exposures several metres wide. V2's midband mineral
 // surface detail is retained separately at bake time, independently by chart.
 double slab=tabular({q.x*.18+q.z*.046,q.y*.285-q.x*.031,q.z*.20+q.y*.049},298);
 double bedpatch=smooth(.435,.574,.78*slab+.22*province)-.48;
 double broad=smooth(.35,.64,.67*shale+.33*province)-.5;
 if(cluster>zone){
  // The physical mesh's radial elevation and signed local curvature distinguish frost-bearing troughs and exposed crests.
  // Relative relief is area-class evidence, never multiplied by a light or ambient visibility.
  double rr=h.x,conv=h.y;
  double exposure=smooth(-4.7,-.05,rr+.56*(shale-.52)+.45*(province-.52)+.34*std::tanh(26*conv));
  double raised=smooth(-3.0,-.42,rr)*smooth(-.012,.052,conv);
  if(dw<48.)exposure=blend(exposure,1.,raised*.56);
  V cold={94,116,124},warm={189,177,156};
  cold=cold+V{12,14,13}*mott;warm=warm+V{19,15,10}*mott;
  cold=cold+V{16,19,18}*bedpatch+V{6,8,7}*broad;
  warm=warm+V{30,25,18}*bedpatch+V{13,9,7}*broad;
  V rock=blend(cold,warm,exposure);
  double gate=0.,nearest_sill=30.;
  for(const Pass& s:land.saddles){
   V d=(u-s.center)*420.;double r2=dot(d,d);
   if(r2>370.)continue;
   nearest_sill=std::min(nearest_sill,sqrt(r2));
   double l=dot(d,s.axis),w2=std::max(0.,r2-l*l);
   double width=4.4+1.25*body;
   double span=9.1+2.6*shale;
   double ell=l*l/(span*span)+w2/(width*width);
   gate=std::max(gate,1.-smooth(.13,1.80,ell));
  }
  gate*=smooth(-5.1,-2.2,rr);
  if(dw<48.)gate*=1.-.56*(1.-gate)*raised;
  V passage={124,141,140};
  passage=passage+V{15,16,14}*mott+V{27,27,22}*bedpatch+V{8,8,7}*broad;
  rock=blend(rock,passage,gate*.95);
  // The western divides are lower and rounder. On the actual convex, elevated
  // shoulder outside a registered pass, expose the warm silicate bed. The
  // mate between its two hollows retains muted bluish gravel through the sill.
  if(dw<48.){
    double upper=smooth(-3.8,-.75,rr+.25*std::tanh(22.*conv));
    double open=1.-smooth(3.0,8.8,nearest_sill);
    double ribs=smooth(4.6,9.0,nearest_sill)*upper*(.8+.2*smooth(-.02,.04,conv));
    double passcoat=open*smooth(-4.2,-1.8,rr);
    rock=blend(rock,passage+V{-6,-6,-5},.80*passcoat);
    rock=rock+V{28,24,15}*(ribs*(.83+.17*province));
  }
  return {rock,cluster*.96,false};
 }
 // Four lithologic units share contacts with the two geometric break-in-slope rings and the edge of the conformal pad.
 // Contacts wander only a small fraction of the widths of their host formations.
 double bedding=field({q.x*.92,q.y*.63+q.z*.15,q.z*.80},8.5,722);
 double w=(body-.5)*1.65+(bedding-.5)*1.75;
 double fade=1.75+.60*shale;
 double foot=smooth(18.-fade,18.+fade,db+w);
 double rim=smooth(37.5-2.25,37.5+2.25,db-w*.80+.56*(plate-.5));
 V floor={91,115,124}, wall={177,158,140}, shoulder={124,140,141}, apron={195,192,177};
 floor=floor+V{11,12,12}*mott+V{16,18,17}*bedpatch+V{7,8,8}*broad;
 wall=wall+V{19,17,14}*mott+V{5.,4.,2.}*(bedding-.5)+V{28,26,21}*bedpatch+V{13,11,9}*broad;
 shoulder=shoulder+V{19,17,13}*mott+V{17,3,-9}*(body-.5)+V{32,29,23}*bedpatch+V{17,12,8}*broad;
 double edgeward=.32+.68*smooth(11.,32.,dp);
 apron=apron+V{9,9,8}*mott+V{25,22,17}*(bedpatch*edgeward)+V{12,11,8}*broad;
 V native=blend(blend(floor,wall,foot),shoulder,rim);
 // The exposed substrate outside the apron is the actual surrounding V2 rock;
 // carry the darker forecourt only through the inward-facing drainage corridor.
 // The optical apron margin winds gently around the frozen physical break.
 double pad=1.-smooth(31.5-.55*broad,37.8+1.15*body,dp+2.35*w+2.15*bedpatch);
 double extent=1.-smooth(43.,53.,db);
 double spill=std::max(extent,corridor*(.82+.18*shale));
 double under=(1.-pad)*spill*.95, top=pad*.92;
 double paint=under+top;
 if(paint<=1.e-9)return {{0,0,0},0,false};
 V composite=(native*under+apron*top)*(1./paint);
 return {composite,paint*(1.-smooth(.025,.15,ice))*smooth(-18.,-17.55,lat),false};
}
extern "C" void paint_local(int nf,int size,const double* uv,const double* xyz,const double* geom,
 int ns,const double* pass,int nr,const double* line,float* pigmentSum,float* weight,uint8_t* count,uint8_t* lock){
 Region land={geo(-14.,0.),geo(-6.,12.),geo(12.,23.),geo(44.,-96.),{},{}};
 for(int j=0;j<ns;j++){const double* s=pass+6*j;land.saddles.push_back({{s[0],s[1],s[2]},{s[3],s[4],s[5]}});}
 for(int j=0;j<nr;j++){const double* s=line+3*j;land.route.push_back({s[0],s[1],s[2]});}
 for(int f=0;f<nf;f++){
   const double* t=uv+6*f;const double* w=xyz+9*f;const double* g=geom+18*f;
   double ax=t[0]*size,ay=t[1]*size,bx=t[2]*size-ax,by=t[3]*size-ay,cx=t[4]*size-ax,cy=t[5]*size-ay;
   double det=bx*cy-by*cx;if(fabs(det)<1.e-12)continue;
   int x0=std::max(0,int(floor(ax+std::min({0.,bx,cx})))),x1=std::min(size-1,int(floor(ax+std::max({0.,bx,cx}))));
   int y0=std::max(0,int(floor(ay+std::min({0.,by,cy})))),y1=std::min(size-1,int(floor(ay+std::max({0.,by,cy}))));
   for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++)for(double sy:{.25,.75})for(double sx:{.25,.75}){
     double px=x+sx-ax,py=y+sy-ay,v=(px*cy-py*cx)/det,z=(bx*py-by*px)/det,u=1.-v-z;
     if(std::min({u,v,z})<0.)continue;
     V point={u*w[0]+v*w[3]+z*w[6],u*w[1]+v*w[4]+z*w[7],u*w[2]+v*w[5]+z*w[8]};
     V feat={u*g[0]+v*g[6]+z*g[12],u*g[1]+v*g[7]+z*g[13],0.};
     auto sample=pigment(point,feat,land);int index=x+y*size;
     ++count[index];if(sample.protectedIce)lock[index]=1;
     weight[index]+=sample.weight;
     pigmentSum[3*index]+=sample.color.x*sample.weight;
     pigmentSum[3*index+1]+=sample.color.y*sample.weight;
     pigmentSum[3*index+2]+=sample.color.z*sample.weight;
   }
 }
}
