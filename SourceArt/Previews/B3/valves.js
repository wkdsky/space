import {Group,PerspectiveCamera,Vector3,MathUtils} from 'three';
import {locations} from './layout.js';

export const valveNames=['北阀','西阀','东阀','南阀'];
const beacon=/^Portal_Beacon([0-3])_signal$/;
const duration=1450;

function setLens(material,ready){
  material.color.setHex(ready?0x088448:0xa91610);
  material.emissive.setHex(ready?0x19f680:0xff2919);
  material.toneMapped=false;
}

export class ValveControls{
  constructor(studio){
    this.studio=studio;
    this.camera=new PerspectiveCamera(38,1,.013,360);
    this.selected=3;
    this.slots=valveNames.map(()=>({progress:0,lamps:[]}));
  }
  attach(id,index,item){
    const slot=this.slots[index];
    item.traverse(n=>{
      if(!n.isMesh)return;
      if(id==='06'||id==='07')n.userData.valve=index;
      const lamp=id==='06'&&n.name==='ValveLamp_signal'?slot:
        id==='01B'?this.slots[beacon.exec(n.name)?.[1]]:null;
      if(lamp){
        n.material=n.material.clone();
        n.userData.lens=true;
        lamp.lamps.push(n.material);
        setLens(n.material,lamp.progress===1);
      }
    });
    if(id!=='07')return item;
    // Rotate about the shaft after orienting the wheel to its wall.
    const mount=new Group(),axis=slot.axis=new Group();
    mount.position.copy(item.position);
    mount.position.y+=locations['07'][2][2]/2;
    mount.quaternion.copy(item.quaternion);
    item.position.set(0,-locations['07'][2][2]/2,0);
    item.quaternion.identity();
    mount.add(axis);axis.add(item);
    return mount;
  }
  showDoor(model){
    model?.traverse(n=>{
      const match=beacon.exec(n.name);
      if(match)setLens(n.material,this.slots[match[1]].progress===1);
    });
  }
  turn(index){
    const slot=this.slots[index];
    this.selected=index;
    if(slot.axis&&slot.start==null&&slot.progress<1){
      slot.start=performance.now();
      if(!this.handle)this.handle=requestAnimationFrame(this.animate);
    }
    this.changed();
  }
  animate=now=>{
    this.handle=0;
    let moving=false,finished=false;
    for(const slot of this.slots){
      if(slot.start==null)continue;
      const t=slot.progress=MathUtils.clamp((now-slot.start)/duration,0,1);
      slot.axis.rotation.z=-2.5*Math.PI*t*t*(3-2*t);
      if(t===1){
        slot.start=null;
        for(const lamp of slot.lamps)setLens(lamp,true);
        finished=true;
      }else moving=true;
    }
    if(moving)this.handle=requestAnimationFrame(this.animate);
    if(finished)this.changed();
    else this.studio.draw();
  };
  reset(){
    cancelAnimationFrame(this.handle);this.handle=0;
    for(const slot of this.slots){
      slot.progress=0;slot.start=null;
      if(slot.axis)slot.axis.rotation.z=0;
      for(const lamp of slot.lamps)setLens(lamp,false);
    }
    this.changed();
  }
  changed(){
    this.showDoor(this.studio.model);
    this.onchange?.();
    this.studio.draw();
  }
  // Both views use the same live meshes and materials.
  render(){
    const {renderer,scene,camera,uniforms}=this.studio;
    const {clientWidth:w,clientHeight:h}=renderer.domElement;
    const stacked=w<h;
    const {viewWidth:a,viewHeight:b}=this.studio;
    const c=stacked?w:w-a,d=stacked?h-b:h;
    const view=this.camera;
    const [x,z,y,yaw=0]=locations['06'][3][this.selected];
    const angle=MathUtils.degToRad(yaw),up=new Vector3(0,1,0);
    const target=new Vector3(0,.225,.16).applyAxisAngle(up,angle).add(new Vector3(x,y,z));
    const dir=new Vector3(.23,.16,1).normalize().applyAxisAngle(up,angle);
    view.aspect=c/d;view.updateProjectionMatrix();
    view.position.copy(target).addScaledVector(dir,Math.max(2.24,2.82/view.aspect));
    view.lookAt(target);
    renderer.setScissorTest(true);
    renderer.setScissor(0,h-b,a,b);renderer.setViewport(0,h-b,a,b);
    renderer.render(scene,camera);
    renderer.setScissor(w-c,0,c,d);renderer.setViewport(w-c,0,c,d);
    uniforms.lookDir.value.set(dir.x,dir.z);
    renderer.shadowMap.autoUpdate=false;
    renderer.render(scene,view);
    renderer.shadowMap.autoUpdate=true;
    renderer.setScissorTest(false);renderer.setViewport(0,0,w,h);
  }
}
