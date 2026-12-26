"""Rebuild the chamber reference surface, sockets and deterministic combat report."""
import math,json,csv
from browser import ROOT as R,browser
from export import write
def model():
 k=json.loads((R/'data/encounter.json').read_text(encoding='utf-8'))
 obj=['# Chamber local axes, +Y up. Terrain collision proxy in metres.']
 N=256
 def height(x,z,r):
    dy=2.8*min(1,max(0,(r-27)/7))
    return dy
 runs=[8,8.8]+[9+.25*i for i in range(77)]+[29.,30.,31.,32.,33.,34.,36.,38.,40.,40.9,42.]
 for i,r in enumerate(runs):
    for j in range(N):
        a=j*math.tau/N;x=r*math.sin(a);z=r*math.cos(a)
        obj.append(f'v {x:.7f} {height(x,z,r):.6f} {z:.7f}')
 obj.append('g WalkRing')
 for i in range(len(runs)-1):
    for j in range(N):
        a=i*N+j+1;b=i*N+(j+1)%N+1
        obj.extend((f'f {a} {a+N} {b+N}',f'f {a} {b+N} {b}'))
 (R/'mesh/HallWalk.obj').write_text('\n'.join(obj)+'\n')
 ox,oy,oz=k['origin']
 pts=[]
 def add(id,x,y,z):
    pts.append([id,x,y,z,-100*(z+oz),100*(x+ox),100*(y+oy)])
 add('Press',0,0,0);add('Window',0,30,0);add('Entry',0,2.8,37);add('DoorD',0,2.8,-40)
 add('LiftFloor',0,2.8,43);add('Receipt',-3.4,2.8,38)
 for ls,h in [('vents',22),('anvils',.45)]:
    for i,(x,z) in enumerate(k[ls]):add(ls+'_'+str(i+1),x,h,z)
 fac=json.loads((R/'data/factories.json').read_text(encoding='utf-8'))
 for f in fac['sites']:
    a=f['id'];u=k['mineInserts'][a]
    add('Factory_'+a,*[v+d-o for v,d,o in zip(f['gate'],u,k['origin'])])
    if a=='A':
        for item in k['looseItems']:
            add(item['id'],*[v+d+q-o for v,d,q,o in zip(f['gate'],u,item['offset'],k['origin'])])
 with open(R/'data/chamber_ue_cm.csv','w',encoding='utf-8-sig') as f:
    w=csv.writer(f);w.writerow(['Name','LocalX','LocalY','LocalZ','UE_X','UE_Y','UE_Z'])
    for r in pts:w.writerow([r[0],*[round(v,5) for v in r[1:]]])
 return {'vertices':len(runs)*N,'triangles':(len(runs)-1)*2*N,'anchors':len(pts)}
def test():
 with browser() as p:
    p.set_default_timeout(7000)
    def ev(js):return p.evaluate('()=>{'+js+'}')
    assert ev('return ZRules')==json.loads((R/'data/encounter.json').read_text(encoding='utf-8'))
    log=ev((R/'tests/encounter.js').read_text(encoding='utf-8')+'\nreturn checkChamber()')
    print(len(log['runs']),log['jumpSeconds'],flush=True)
    ev("ZUI.open(false)")
    p.locator('#zp .ztest button').nth(2).click()
    assert ev("return [ZUI.state.ground.length,ZUI.state.air.length]")==[30,5]
    p.keyboard.press('w');assert not ev("return ZUI.state.team[0].auto")
    p.locator('#zauto').click();assert ev("return ZUI.state.team[0].auto")
    ev('ZUI.quit(false);ZUI.start(5);ZUI.frame(2.17)')
    p.keyboard.press('Space')
    assert ev('ZUI.frame(.8);return ZUI.state.team[0].hp')==100
    ev('ZUI.quit(false);ZUI.leave(false);initRun();handleField("B");handleField("C");fieldInspect("A")')
    assert ev("return !occupied(A)&&!zSave.bits&&!zSave.dry&&!('ammo' in zSave)&&!('taken' in zSave)")
    ev("showField();renderSim();camSet=false;updateCam(0);place();updateInfo();R.render(world,camera)")
    point=ev("let q=fieldKit.balls[0].getWorldPosition(V());q.y+=.63;q.project(camera);return [W*(1+q.x)/2,H*(1-q.y)/2]")
    p.mouse.click(*point)
    assert ev("return ownerBag()[0]==='EMP_01'")
    assert ev('selectVisitor(1);return !pickOne(0)&&pickOne(1)&&pickOne(2)')
    assert ev('useEarly(1,0);return localCrew.map(o=>o.items.length)')==[1,1,0,0]
    assert ev('return fieldKit.balls.filter(o=>o.visible).length')==7
    ev("fieldMenu()")
    p.locator('#sheet button').filter(has_text='载入四厂').click()
    assert ev("for(let i=0;i<8;i++)pickOne(i);selectVisitor(1);pickOne(8);pickOne(9);selectVisitor(0);return localCrew.map(o=>o.items.length)")==[8,2,0,0]
    assert ev("return !fieldKit.balls.some(o=>o.visible)&&new Set(localCrew.flatMap(o=>o.items)).size===10")
    ev("fieldInspect('B')")
    p.locator('#floater button').filter(has_text='转动排水阀').click()
    assert ev("return zSave.dry")
    ev("fieldInspect('C')")
    p.locator('#floater button').filter(has_text='右链 · 击断').click()
    assert not ev("handleField('C',1);return mineLoad().furnace")
    p.locator('#floater button').filter(has_text='左链 · 击断').click()
    assert ev("return mineLoad().furnace&&mineLoad().sealed")
    ev("handoff();ZUI.party(2)")
    p.locator('#zp .gold').click()
    ev("ZUI.frame(5.2)")
    p.keyboard.press('q');p.keyboard.press('2');p.keyboard.press('q')
    assert ev("return localCrew.map(o=>o.items.length)")==[7,1,0,0]
    assert ev("gate(D).taken=false;D.boot=0;return ZUI.state.opt.sealed&&!mineLoad().sealed")
    ev("ZUI.quit(false);ZUI.start()")
    assert ev("return !ZUI.state.opt.sealed&&ZUI.state.team[0].pack.items.length===7&&ZUI.state.team[1].pack.items.length===1")
    ev("ZUI.state.team.forEach(o=>o.hp=0);ZUI.frame(.1)")
    assert ev("return ZUI.state.finished==='lost'&&!stageDone")
    ev("window.formsSeen=[];window.addEventListener('noctis:phase',e=>formsSeen.push(e.detail.form));ZUI.quit(false);gate(D).taken=true;ZUI.start();ZUI.frame(220)")
    assert ev("return ZUI.state.finished==='won'&&zSave.dead&&stageDone&&zSave.cast===1&&!zSave.chip")
    assert ev('return formsSeen')==['Phase01','Phase02','Phase03']
    p.locator('#zclaim').click()
    assert ev("return zSave.chip&&!squads.length")
    ev("ZUI.exitWin();for(let i=0;i<9000;i++)stepSim(1/30);")
    log['linked']=ev('return {stageDone,chip:zSave.chip,owners:localCrew.map(o=>o.items.length),forms:formsSeen,delivered,qty,unlocked:ready(),jobs:team.map(u=>u.job)}')
    assert log['linked']['qty']>0 and log['linked']['owners']==[7,1,0,0]
    log['model']=model()
    write(R/'reports/encounter.json',log);print(log['linked'],log['model'])
if __name__=='__main__':test()
