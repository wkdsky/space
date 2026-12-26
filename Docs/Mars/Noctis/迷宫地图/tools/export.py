from browser import ROOT as R,browser
import json,csv
from audit import audit
def write(p,obj):
    p.write_text(json.dumps(obj,ensure_ascii=False,indent=2,allow_nan=False)+'\n',encoding='utf8')
def export():
    with browser() as page:
        x=page.evaluate((R/'tools/collect.js').read_text(encoding='utf8'))
        for key,obj in x.items():
            write(R/'data'/f'{key}.json',obj)
        with open(R/'data'/'anchors_ue_cm.csv','w',newline='',encoding='utf-8-sig') as f:
            w=csv.writer(f);w.writerow(['Name','Kind','Owner','X','Y','Z'])
            for a in x['anchors']:w.writerow([a['id'],a['kind'],a['owner'],*(round(z,4) for z in a['ue_cm'])])
        audit(x['terrain'],R/'reports')
        print('Anchors',len(x['anchors']),'spawns',len(x['enemies']['spawns']))
        if '--glb' in __import__('sys').argv:
            from mesh import export_mesh
            export_mesh(page)
if __name__=='__main__':export()
