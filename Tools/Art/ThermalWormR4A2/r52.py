"""R5.2 BM. Reuse R4A.2 kinematics and UVs, export only under R5_2_Worm."""
import sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build, rig
from checks import audit, fresh
from anatomy import Form, V, X, Z, sin, cos, tau, ring, radians
from mathutils import Euler
import bpy as b
import numpy as np
import json

source = rig.OUT
out = source.parent / "R5_2_Worm"
rig.OUT = build.OUT = out


class Sculpt(Form):
    def skull(self):
        self.thin = {}
        super().skull()
        # Leave the approved common meridian untouched on the inner face.
        # Narrow the luminous strip while burying its centre under the keratin lips.
        m, n = (15, 12) if self.young else (18, 16)
        for k, name in enumerate(self.hinges):
            ids = self.groups[name]
            for i in range(m+1):
                row = ids[1+(i-1)*(n+1):1+i*(n+1)] if i else ids[:1]
                for j, idx in enumerate(row):
                    edge = min(j, n-j)
                    p = self.v[idx]
                    direction = (p - X*.37*self.scale).normalized()
                    wear = sin(i*.77+1.6*k+j*.9)*sin(i*.41-j*1.73)
                    if edge < 3:
                        if edge:
                            anchor = self.v[row[0 if j<=n//2 else n]]
                            p = anchor.lerp(p, (.43 if edge==1 else .71) + .1*wear)
                        # Boundary deviations depend on latitude alone, common to both valves.
                        p -= direction*self.scale*((.024+.004*sin(i*1.42)) if not edge
                                                  else .013+.002*wear if edge==1 else .002)
                        self.rgb[idx] = (.056, .16, .69+.075*wear)[edge]
                        self.thin[idx] = (.55, 1., .25)[edge]
                    else:
                        # Faceted epidermal scales and minor asymmetry break up the spherical silhouette.
                        p += direction*self.scale*(.014*wear + .009*sin(j*1.32+i*.48+k))
                        self.rgb[idx] *= 1 + .20*wear
                    self.v[idx] = p

    def loft(self, tag, rows, bone, mat, value=.8, *args, **kwargs):
        if tag not in ("Orbit", "Eye", "Glint"):
            return super().loft(tag, rows, bone, mat, value, *args, **kwargs)
        if tag == "Orbit":
            # The old eye centre and optical axis are preserved. Carve a local bowl in the petal.
            a, b0 = (sum(r, V())/len(r) for r in rows[:2])
            axis = (b0-a).normalized()
            radius = (rows[0][0]-a).length/.43
            center = a + axis*.64*radius
            side = Z.cross(axis).normalized()
            up = axis.cross(side)
            self.lens = center, axis, radius, side, up
            self.glint = 0
            panel = self.groups[bone]
            segments = 12 if self.young else 16
            for j, idx in enumerate(panel[:len(panel)//2]):
                if j == 0 or (j-1)%(segments+1) in (0, 1, segments-1, segments):
                    continue
                delta = self.v[idx]/self.scale-center
                h = delta.dot(axis)
                q = (delta-axis*h).length/radius
                if q < 1.38 and h > -.5:
                    blend = min(1, (1.38-q)/.67)
                    self.v[idx] -= axis*self.scale*radius*.33*blend
                    self.rgb[idx] *= 1-.84*blend
            # Broken brow ridge rolls inward to a steep, dark limbus.
            profile = [(-.68,.39,.045),(-.53,1.01,.11),(-.28,1.30,.31),
                       (-.08,1.26,.51),(.13,1.12,.65),(.23,.96,.39),
                       (.19,.82,.115),(.03,.714,.035),(-.18,.54,.018)]
        elif tag == "Eye":
            profile = [(-.32,.42,.016),(-.20,.59,.012),(-.09,.70,.024),
                       (.06,.72,.055),(.19,.666,.17),(.29,.58,.62),
                       (.375,.47,.92),(.435,.345,.28),(.473,.19,.028),(.49,.057,.008)]
        else:
            # Two glints sit in the outer cornea, occupying less than 1% of the projected iris.
            x, y, z, r = [(-.19,.27,.425,.064),(-.044,.337,.424,.027)][self.glint]
            self.glint += 1
            profile = [(-.046,r*.53,1),(0,r,1),(.021,r*.71,1),(.03,r*.16,1)]
        center, axis, radius, side, up = self.lens
        if tag == "Glint":
            center = center + radius*(side*x + up*y + axis*z)
        n = 9 if tag == "Glint" else 32
        def point(i, angle):
            depth, r, _ = profile[i]
            if tag == "Orbit":
                # Local tilt follows shell curvature; the orbital wall has a scalloped edge.
                edge = max(0, 1-abs(i-3)/3)
                depth += edge*(.075*sin(5*angle)+.033*cos(11*angle)+.14*sin(angle))
                r *= 1 + edge*(.052*sin(7*angle)+.075*cos(2*angle))
            return center + radius*(axis*depth + r*(side*cos(angle)+up*sin(angle)))
        start = len(self.v)
        rows = [ring(n, lambda a: point(i,a)) for i in range(len(profile))]
        super().loft(tag, rows, bone, mat, lambda i,j: profile[i][2])
        if tag == "Orbit":
            for q in range(len(self.v)-start):
                self.thin[start+q] = (.0,.0,.12,.4,.75,.7,.29,.1,.0)[q//n]


def freeze(obj):
    scene = b.context.scene
    scene.frame_set(36)
    graph = b.context.evaluated_depsgraph_get()
    mesh = b.data.meshes.new_from_object(obj.evaluated_get(graph),
        preserve_all_data_layers=True, depsgraph=graph)
    assert len(mesh.uv_layers) == 1 and not mesh.shape_keys and len(mesh.materials) == 5
    mesh.transform(Euler(tuple(map(radians, (-16,-17,-132))), "XYZ").to_matrix().to_4x4())
    xyz = np.array([v.co[:] for v in mesh.vertices])
    xyz -= (xyz.max(0)+xyz.min(0))/2
    xyz *= min(.592/np.linalg.norm(xyz[:,:2], axis=1).max(), 2.1/np.ptp(xyz[:,2]))
    mesh.vertices.foreach_set("co", xyz.astype("f").ravel())
    mesh.update()
    name = "SM_Eco_SpecimenBM"
    specimen = b.data.objects.new(name, mesh)
    scene.collection.objects.link(specimen)
    b.ops.object.select_all(action="DESELECT")
    b.context.view_layer.objects.active = specimen
    specimen.select_set(True)
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.
    path = out/(name+".fbx")
    b.ops.export_scene.fbx(filepath=str(path), use_selection=True, object_types={"MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="-Y", axis_up="Z",
        use_triangles=True, colors_type="LINEAR", mesh_smooth_type="FACE", bake_anim=False,
        path_mode="RELATIVE")
    sys.path.insert(0, str(Path(__file__).parent.parent/"EcoBase"))
    from spec31 import read_fbx, triangles
    chunks = read_fbx(path.read_bytes())
    points, faces, _, _ = triangles(chunks)
    assert np.allclose(points, xyz, atol=2e-6)
    assert len(faces) == len(mesh.loop_triangles) and len(np.unique(chunks["Materials"])) == 5
    assert chunks["Colors"].reshape(-1,4)[:,1].max() > .98
    clearance = .75*cos(tau/88)-np.linalg.norm(points[:,:2], axis=1).max()
    assert clearance > .15 and np.max(np.abs(points[:,2])) < 1.06
    print("Frozen FBX readback", len(faces), "glass clearance m", clearance, flush=True)


def main():
    rig.Form = Sculpt
    old = json.loads((source/"R4A_2_Worm_Build_Report.json").read_text("utf8"))["build"]
    for young in (False, True):
        fresh()
        pack = rig.make(young)
        obj, skeleton, act, rev, form, stats = pack
        masks = obj.data.color_attributes["Masks"].data
        for idx, weight in form.thin.items():
            masks[idx].color[1] = weight
        assert not stats["non_manifold"] and stats["bones"] == old[int(young)]["bones"]
        audit(*pack)
        assert not stats["intrusions"] and not stats["open_panel_contacts"]
        assert not any(stats["closed_teeth_hits"].values()) and not any(stats["closed_sheath_hits"].values())
        assert stats["max_join_mm"] < .002 and stats["reverse_max_error_m"] < 1.e-6
        print("Checks", stats["samples"], stats["max_join_mm"], stats["heat_max_error"], flush=True)
        if young:
            freeze(obj)
        build.export(*pack)
        fresh()
        path = out/(stats["name"]+".fbx")
        b.ops.import_scene.fbx(filepath=str(path), use_anim=True, anim_offset=0, use_image_search=False)
        mesh = next(o.data for o in b.context.scene.objects if o.type == "MESH")
        arm = next(o.data for o in b.context.scene.objects if o.type == "ARMATURE")
        assert stats["bones"] == {j.name:j.parent.name if j.parent else None for j in arm.bones}
        assert len(mesh.loop_triangles) == stats["tris"] and len(mesh.materials) == 5
        assert mesh.shape_keys.key_blocks.get("RollSheath") and len(mesh.uv_layers) == 1
        assert len(b.data.actions) >= 2
        print("FBX readback", path, len(arm.bones), len(mesh.loop_triangles), flush=True)


if __name__ == "__main__":
    main()
