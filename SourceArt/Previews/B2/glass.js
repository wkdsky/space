import * as T from 'three'

// The exported panes share an opaque material with their frames. Cut only the
// clear areas in the assembled view. The original-proportions view stays untouched.
export function glaze(root,id){
  const [x,y,z]=root.userData.extent
  const isRoom=id==='17'
  const mask=isRoom?`
    vec3 q=vec3(20.,4.5,8.)*vB2;
    float ax=abs(q.x),az=abs(q.z);
    float rx=min(abs(ax-3.57),abs(ax-7.25));
    if(q.z<0.)rx=min(rx,ax);
    if(az>3.24&&pane(rx,q.y-2.09,1.365,1.33,.33))discard;
    if(ax>8.95&&pane(az-1.65,q.y-2.09,1.21,1.33,.30))discard;
  `:`
    if(pane(vB2.x,vB2.y-.518,.419,.386,.018))discard;
  `
  const mat=new T.MeshPhysicalMaterial({color:0x95bdc9,metalness:.08,roughness:.19,opacity:.14,transparent:true,
    side:T.DoubleSide,depthWrite:false,envMapIntensity:1.3})
  root.updateMatrixWorld(true)
  root.traverse(n=>{
    if(!n.isMesh)return
    n.castShadow=false
    const m=new T.Matrix4().makeScale(1/x,1/y,1/z).multiply(n.matrixWorld)
    n.material.onBeforeCompile=shader=>{
      shader.uniforms.uToB2={value:m}
      shader.vertexShader='uniform mat4 uToB2; varying vec3 vB2;\n'+shader.vertexShader.replace('#include <begin_vertex>',
        '#include <begin_vertex>\nvB2=(uToB2*vec4(position,1.)).xyz;')
      shader.fragmentShader=`varying vec3 vB2;
        bool pane(float u,float v,float a,float b,float r){
          return abs(u)<a && abs(v)<b && abs(u)+abs(v)<a+b-r;
        }
      `+shader.fragmentShader.replace('#include <clipping_planes_fragment>','#include <clipping_planes_fragment>\n'+mask)
    }
    n.material.customProgramCacheKey=()=>'B2Pane'+id
  })
  const pane=(px,py,pz,w,h,side=false)=>{
    const plane=new T.Mesh(new T.PlaneGeometry(w,h),mat)
    plane.position.set(px,py,pz)
    if(side)plane.rotation.y=Math.PI/2
    root.add(plane)
  }
  if(isRoom){
    for(const side of [-1,1]){
      for(const px of [-7.25,-3.57,3.57,7.25])pane(x*px/20,y*.464,z*.451*side,x*.139,y*.602)
      for(const pz of [-1,1])pane(x*.471*side,y*.464,z*.206*pz,z*.308,y*.602,true)
    }
    pane(0,y*.464,-z*.451,x*.139,y*.602)
  }else pane(0,y*.518,0,x*.84,y*.78)
}
