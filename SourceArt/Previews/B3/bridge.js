import {AnimationMixer,LoopOnce,MathUtils} from 'three';

export const cameras={
  '全桥':[[0,.65,11.25],[1,.26,.065],20],
  '中央岛':[[0,.44,4.87],[.76,.17,1],6.65],
  '入口槽':[[0,.52,17.61],[-.79,.16,-1],7.04],
  '对接':[[0,.56,11.25],[1,.22,.35],5.98],
  '桥底':[[0,.15,11.25],[.04,-.24,-1],1.78]
};

export class BridgeDrive{
  constructor(studio){
    this.studio=studio;
    this.shot='全桥';
    this.time=0;
    this.direction=0;
  }
  attach({scene,animations}){
    const clip=animations.find(c=>c.name==='B3_Deploy');
    if(!clip||clip.duration!==4)throw Error('Missing bridge sequence');
    this.root=scene;
    this.mixer=new AnimationMixer(scene);
    this.action=this.mixer.clipAction(clip).setLoop(LoopOnce,1);
    this.action.clampWhenFinished=true;
    this.action.play().paused=true;
    scene.traverse(n=>{
      if(!n.isMesh)return;
      n.castShadow=n.receiveShadow=true;
      n.userData.id=n.userData.asset;
    });
    this.studio.room.add(scene);
    this.seek(0);
  }
  get phase(){
    const t=this.time;
    if(t<=0)return '已收纳';
    if(t>=4)return '已接通';
    if(t<2.73)return this.direction<0?'双向回收':'双向出轨';
    if(t<3.06)return this.direction<0?'桥头分离':'桥头合龙';
    if(t<3.32)return this.direction<0?'锁销释放':'锁销插入';
    return this.direction<0?'降桥折栏':'抬升立栏';
  }
  seek(t){
    if(!this.action)return;
    this.time=MathUtils.clamp(t,0,4);
    this.action.time=this.time;
    this.mixer.update(0);
    this.studio.draw();
    this.onchange?.();
  }
  pause(){
    cancelAnimationFrame(this.handle);
    this.direction=0;
    this.onchange?.();
  }
  play(direction){
    if(!this.action)return;
    this.pause();
    if((direction>0&&this.time>=4)||(direction<0&&this.time<=0))return;
    this.direction=direction;
    let last=performance.now();
    const tick=now=>{
      // Suspend in background tabs instead of jumping across the docking sequence.
      const step=Math.min(80,Math.max(0,now-last))*.001;
      last=now;
      this.seek(this.time+direction*step);
      if(direction>0?this.time===4:this.time===0){this.pause();return}
      this.handle=requestAnimationFrame(tick);
    };
    this.handle=requestAnimationFrame(tick);
    this.onchange?.();
  }
}

