from browser import ROOT as R,browser
from export import write
import json,math
from audit import audit
from pathlib import Path
def run():
    results={}
    with browser() as p:
        saved=p.evaluate((R/'tools/collect.js').read_text(encoding='utf-8'))
        for k,value in saved.items():
            assert value==json.loads((R/'data'/(k+'.json')).read_text(encoding='utf-8')), 'Outdated data: '+k
        results['exportMatches']=list(saved)
        audit(saved['terrain'],R/'reports')
        assert len({a['id'] for a in saved['anchors']})==len(saved['anchors'])
        for k in ('clearance','paths','rooms','attack','split','supply','commands'):
            js=(R/'tests'/(k+'.js')).read_text(encoding='utf-8')
            obj=p.evaluate('()=>{initRun();view("orbit");renderSim();return (()=>{'+js+'\n})()}')
            print(k,obj,flush=True);results[k]=obj
            if k=='clearance': assert not obj['hits'] and obj['spans']==102
            if k=='paths':assert not obj
            if k=='attack':assert all(taken and posts==2 and left==0 and job=='守备' for _,sec,taken,job,posts,left,*_ in obj)
            if k=='supply':
                for i in range(0,len(obj),2):
                    name,initial,empty,alarm,neighbor,deep,reclaim,restart,running,alarmAfter=obj[i]
                    assert 0<empty<alarm<reclaim and neighbor and deep and restart and running and not alarmAfter and obj[i+1][1]
        # UI event tests. RAF is manually ticked for deterministic input.
        def update():
            p.evaluate('()=>{renderSim();camSet=false;updateCam(0);place();updateInfo();R.render(world,camera)}')
        p.evaluate("()=>{initRun();commandDemo()}");update()
        p.locator('[data-bot="1"]').click();p.keyboard.down('Shift');p.locator('[data-bot="9"]').click();p.keyboard.up('Shift')
        assert p.evaluate('()=>chosen.size')==2
        p.mouse.click(503,274,button='right');assert p.evaluate('()=>chosen.size')==0
        p.evaluate("()=>{selectedModel=2;upgrade(0)}");update()
        aa=p.locator('#dockD .avatars').bounding_box()
        p.mouse.move(aa['x']+1,aa['y']+1);p.mouse.down();p.mouse.move(aa['x']+aa['width']-1,aa['y']+aa['height']-1,steps=3);p.mouse.up()
        arr=p.evaluate('()=>[...chosen]');assert set(arr)=={2,3,4,5,7,8},arr
        p.locator('#dockA .assign').click();update()
        assert p.locator('#dockA .face').count()==6
        results['mouse']={'boxSelection':arr,'lockedExcluded':[1,6],'assignedToA':6}
        p.keyboard.press('e');update()
        p.locator('#inspectJoints').click();update()
        assert p.locator('#floater option').count()==58
        p.locator('#floater select').select_option('83');update()
        assert p.evaluate('()=>jointIndex')==83
        p.locator('#btncargo').click();update()
        for i in range(5):
            p.locator('#floater .shipment').nth(i).click();update()
            assert p.evaluate('()=>watchLine.e===shipments['+str(i)+']')
        for k in [1,0]:
            p.evaluate("(i)=>{accessView();pass.at='pc'+i;pass.key=true;insideRoutes[i].guards[0].hp.fill(0);inspectRoom(i)}",k);update()
            x,y,z=p.evaluate("(i)=>screenXY(insideRoutes[i].display.getWorldPosition(V()))",k)
            p.mouse.click(x,y);update()
            assert p.evaluate("(i)=>pass.ok[i]",k)
        results['inspector']={'stairCount':58,'cameraJump':'R084','followedAll':True,'screenPicking':True}
    results['status']='passed'
    write(R/'reports/regression.json',results)
if __name__=='__main__':run()
