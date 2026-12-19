import * as T from 'three';


// A repeatable 7 × 7 jittered seed lattice in each of the eight ice sectors.
function crackedIce(){
  let seed=331;
  const random=()=>((seed=Math.imul(1664525,seed)+1013904223>>>0)/4294967296);
  const positions=[],colors=[],edges=[];
  for(const u of [-12,0,12])for(const v of [-12,0,12]){
    if(!u&&!v)continue;
    const pts=Array.from({length:49},(_,i)=>[u+(i%7-3+random()-.5)*1.71,v+(Math.floor(i/7)-3+random()-.5)*1.71]);
    for(const p of pts){
      let ring=[[-6,-6],[-6,6],[6,6],[6,-6]].map(([a,b])=>[u+a,v+b]);
      for(const q of pts){
        if(p===q)continue;
        const f=t=>(q[0]-p[0])*(t[0]-(q[0]+p[0])/2)+(q[1]-p[1])*(t[1]-(q[1]+p[1])/2);
        const next=[];
        for(let i=0;i<ring.length;i++){
          const a=ring[i],b=ring[(i+1)%ring.length],da=f(a),db=f(b);
          if(da<=0)next.push(a);
          if((da>0)!==(db>0))next.push(a.map((t,k)=>t+(b[k]-t)*da/(da-db)));
        }
        ring=next;
      }
      const color=new T.Color(0x286381).lerp(new T.Color(0x92bed4),.13+random()*.35);
      const h=.012+random()*.012;
      const top=ring.map(t=>[p[0]+(t[0]-p[0])*.978,h,p[1]+(t[1]-p[1])*.978]);
      const bottom=top.map(([x,,z])=>[x,-.155,z]);
      function tri(a,b,c,tint){
        positions.push(...a,...b,...c);
        for(let i=0;i<3;i++)colors.push(tint.r,tint.g,tint.b);
      }
      top.forEach((a,i)=>{
        const j=(i+1)%top.length,b=top[j],c=bottom[i],d=bottom[j];
        tri([p[0],h,p[1]],a,b,color);edges.push(...a,...b);
        const side=color.clone().multiplyScalar(.44);
        tri(a,c,b,side);tri(c,d,b,side);
      });
    }
  }
  const g=new T.BufferGeometry(),e=new T.BufferGeometry();
  g.setAttribute('position',new T.Float32BufferAttribute(positions,3));
  g.setAttribute('color',new T.Float32BufferAttribute(colors,3));g.computeVertexNormals();
  e.setAttribute('position',new T.Float32BufferAttribute(edges,3));
  const ice=new T.Mesh(g,new T.MeshStandardMaterial({vertexColors:true,roughness:.39,metalness:.24,side:T.DoubleSide}));
  ice.material.onBeforeCompile=shader=>{
    shader.vertexShader='varying vec2 localXZ;\n'+shader.vertexShader.replace('#include <begin_vertex>','#include <begin_vertex>\nlocalXZ=position.xz;');
    shader.fragmentShader=`varying vec2 localXZ;
      float hash(vec2 a){return fract(sin(dot(a,vec2(12.9898,78.233)))*43758.55);}
      float frost(vec2 q){
        vec2 id=floor(q),v=fract(q);v=v*v*(3.-2.*v);
        return mix(mix(hash(id),hash(id+vec2(1,0)),v.x),mix(hash(id+vec2(0,1)),hash(id+vec2(1,1)),v.x),v.y);
      }
      `+shader.fragmentShader.replace('#include <color_fragment>',`#include <color_fragment>
        float crystal=frost(localXZ*1.7)*.43+frost(localXZ*8.)*.26+frost(localXZ*39.)*.18+frost(localXZ*115.)*.13;
        float rim=1.-smoothstep(0.,1.9,18.-max(abs(localXZ.x),abs(localXZ.y)));
        float tower=1.-smoothstep(.4,1.38,length(mod(localXZ+6.,12.)-6.));
        diffuseColor.rgb*= (.53+crystal*.76)* (1.-.53*rim)*(1.-.66*tower);
        diffuseColor.rgb+=vec3(.08,.105,.14)*smoothstep(.58,.82,crystal);`);
  };
  ice.add(new T.LineSegments(e,new T.LineBasicMaterial({color:0xdcfcff,transparent:true,opacity:.44})));
  ice.receiveShadow=true;
  return ice;
}

function waterSurface(){
  const water=new T.Mesh(new T.PlaneGeometry(36,39.74),new T.ShaderMaterial({
    uniforms:{},side:T.DoubleSide,transparent:true,depthWrite:false,
    vertexShader:`varying vec3 p;
    void main(){p=(modelMatrix*vec4(position,1.)).xyz;
    gl_Position=projectionMatrix*viewMatrix*vec4(p,1.);}`,
    fragmentShader:`varying vec3 p;
    void main(){
      vec2 a=p.xz;
      vec2 v=a*16.;
      for(int i=1;i<5;i++)v+=vec2(sin(v.y*.9+v.x*.3),sin(v.x+v.y*.26))*.68;
      float shimmer=pow(.5+.5*sin(v.x*.34+v.y*.85),5.)*abs(sin(a.y*1.77+a.x));
      float edge=pow(1.-abs(normalize(cameraPosition-p).y),2.);
      vec3 c=mix(vec3(.003,.056,.088),vec3(.06,.51,.64),shimmer*.15+edge*.5);
      gl_FragColor=vec4(c,.6+edge*.2);
      #include <tonemapping_fragment>
      #include <colorspace_fragment>
    }`
  }));
  water.rotation.x=-Math.PI/2; water.position.set(0,-.398,1.87);
  return water;
}

// The solid pool, raised station and pier are part of the shell GLB.
export function makeBasin(parent){
  const ice=crackedIce(),water=waterSurface();
  ice.position.y=-.355;
  parent.add(ice,water);
  return {ice,water};
}
