"""Generate the R5.2 surface print delta. Run with python -B from the project."""
import io
import io32
import io31
import paint3
import paint31
import hubtex3
import habtex3
import labtex3
import numpy as np

def build():
    io31.art=io32.art.parent/'R5_2'
    io31.tex=paint3.tex=io31.art/'Textures'
    def selected(name,*args,**kw):
        if name in ('WiringBlueprint','HabKiosk','PodFrost','PodNumbers','DeskControl','EmployeeID') or name.startswith('HubScope'):
            paint3.bake(name,*args,**kw)
    habtex3.blueprint(selected)
    habtex3.prints(selected)
    surface=hubtex3.surface(selected)
    hubtex3.card(surface)
    hubtex3.screens(surface)
    hubtex3.instruments(surface)
    data=io.BytesIO()
    io32.power_marks().save(data,'PNG')
    paint3.pending[paint3.tex/io32.labels.name]=data.getvalue()
    paint3.equipment()
    paint31.cabinet_ids()
    labtex3.cores(np.random.default_rng(30127),include_burnt=False)
    paint31.burnt()
    labtex3.tags()
    labtex3.scans(np.random.default_rng(9031),include_guides=False)
    io32.desk_plates(paint3.bake)
    # Import only changed channels. Never overwrite historical round sources.
    for path,data in list(paint3.pending.items()):
        source=next((p for p in [io32.tex/path.name,io32.base/'Textures'/path.name] if p.is_file()),None)
        assert source,path
        if source.read_bytes()==data:del paint3.pending[path]
    paint3.flush()

if __name__=='__main__':build()
