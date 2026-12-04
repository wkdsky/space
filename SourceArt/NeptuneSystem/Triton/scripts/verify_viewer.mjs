/* Offline contract test for the self-contained file. Tests generated JavaScript,
   resource uploads and runtime interaction matrices using a recording WebGL2
   interface. PNGs are rendered separately with the same shaders on real EGL.
   This is not an automated browser screenshot. */
import fs from 'node:fs';
import vm from 'node:vm';
import crypto from 'node:crypto';
import path from 'node:path';
import assert from 'node:assert/strict';
const arg=process.argv[2]??'assets/Triton_Viewer.html', dir=path.dirname(arg);
const html=fs.readFileSync(arg,'utf8'), tags=[...html.matchAll(/<script\b([^>]*)>([\s\S]*?)<\/script>/gi)];
const body=tags.find(t=>!t[1].trim())[2], byid=Object.fromEntries(tags.filter(t=>/id="/.test(t[1])).map(t=>[t[1].match(/id="([^"]+)"/)[1],t[2]]));
const raw=Buffer.from(byid.mesh.trim(),'base64');
assert.deepEqual(raw,fs.readFileSync(path.join(dir,'SM_Triton.glb')));
const hash=crypto.createHash('sha256').update(raw).digest('hex');
const jl=raw.readUInt32LE(12);const doc=JSON.parse(raw.subarray(20,20+jl));
const ix=doc.accessors[doc.meshes[0].primitives[0].indices], params=doc.materials[0].pbrMetallicRoughness;
assert.ok(byid.vs.includes('lightVP') && byid.fs.includes('depthMap'));
assert.ok(!/<(?:script|link|img)[^>]*\b(?:src|href)=["'](?:https?:|\/\/)/i.test(html));
const cameras=JSON.parse(byid.cameras), captured={uploads:[],frames:0,uniforms:{},boundTextures:[],calls:{}};
const events={}, raf=[];
const fake=(id='')=>({id,children:[],appendChild(x){this.children.push(x)},add(x){this.children.push(x)}, setAttribute(k,v){this[k]=v},addEventListener(k,f){this[k]=f}});
const mapping=Object.fromEntries(['preset','albedo','shadowDiag','reset','readout','status'].map(id=>[id,fake(id)]));
for(const [id,textContent] of Object.entries(byid))mapping[id]={textContent};
const canvas=fake('canvas');
Object.assign(canvas,{width:0,height:0,clientWidth:900,clientHeight:900,focus(){},setPointerCapture(){}});
const methods={createProgram:()=>({}),createShader:()=>({}),getShaderParameter:()=>true,getProgramParameter:()=>true,
 createVertexArray:()=>({}),createBuffer:()=>({}),createTexture:()=>({}),createFramebuffer:()=>({}),getExtension:()=>null,
 getUniformLocation:(_,n)=>n,checkFramebufferStatus:()=>gl.FRAMEBUFFER_COMPLETE,
 bufferData(t,data){captured.uploads.push(data.length)},uniformMatrix4fv(n,transpose,arr){assert.ok(!transpose);captured.uniforms[n]=[...arr]},
 drawElements(_,n,t){assert.equal(n,ix.count);assert.equal(t,ix.componentType);captured.frames++},
 uniform1f(n,v){captured.uniforms[n]=v},texImage2D(...a){captured.boundTextures.push(a.length)}};
const constants={NONE:0,UNSIGNED_SHORT:5123,UNSIGNED_INT:5125,UNSIGNED_BYTE:5121}, extra=new Map();
const gl=new Proxy(methods,{get(t,k){if(k in t)return t[k];if(k in constants)return constants[k];if(k.toUpperCase()===k){if(!extra.has(k))extra.set(k,100+extra.size);return extra.get(k)}
 return (..._)=>{captured.calls[k]=(captured.calls[k]??0)+1};
}});
canvas.getContext=(k)=>{assert.equal(k,'webgl2');return gl;};
class TestImage{set src(s){queueMicrotask(()=>this.onload());}}
const w={devicePixelRatio:1,addEventListener(k,f){events[k]=f}};
const ctx={document:{getElementById:k=>mapping[k],querySelector:()=>canvas,createElement:()=>fake()},window:w,
 crypto:crypto.webcrypto,Image:TestImage,Blob,URL,DataView,Uint8Array,Float32Array,TextDecoder,atob,
 requestAnimationFrame:f=>raf.push(f),console};
vm.createContext(ctx);const script=new vm.Script(body);const promise=script.runInContext(ctx);await promise;
function flush(){while(raf.length)raf.shift()();}
flush();assert.equal(mapping.status.hidden,true,mapping.status.textContent);
assert.equal(captured.uniforms.roughness,params.roughnessFactor);
assert.ok(captured.uploads.length>=2 && captured.boundTextures.length===2);
function compare(c){const ref=c.VP_row_major[0].flatMap((_,j)=>c.VP_row_major.map(r=>r[j]));const err=Math.max(...ref.map((n,i)=>Math.abs(captured.uniforms.VP[i]-n)));assert.ok(err<.001,`camera ${c.id} matrix error ${err}`);return err;}
let worst=0;
for(const c of cameras){canvas.clientWidth=c.width;canvas.clientHeight=c.height;mapping.preset.value=c.id;mapping.preset.onchange();flush();worst=Math.max(worst,compare(c));}
const c=cameras.find(c=>c.id==='Orbit_South');canvas.clientWidth=c.width;canvas.clientHeight=c.height;mapping.preset.value=c.id;mapping.preset.onchange();flush();
const start=JSON.stringify(captured.uniforms.VP);
canvas.pointerdown({pointerId:1,clientX:100,clientY:200});canvas.pointermove({pointerId:1,clientX:160,clientY:215});canvas.pointerup({pointerId:1});flush();
assert.notEqual(JSON.stringify(captured.uniforms.VP),start);mapping.reset.onclick();flush();assert.equal(JSON.stringify(captured.uniforms.VP),start);
canvas.wheel({deltaY:100,preventDefault(){}});flush();assert.notEqual(JSON.stringify(captured.uniforms.VP),start);
mapping.albedo.onclick();flush();assert.equal(captured.uniforms.flatMode,1);mapping.albedo.onclick();flush();assert.equal(captured.uniforms.flatMode,0);
assert.equal(captured.uniforms.correctReceiver,1);
assert.match(html,/id="shadowDiag"[^>]*aria-pressed="true"[^>]*>恢复原阴影采样/);
mapping.shadowDiag.onclick();flush();assert.equal(captured.uniforms.correctReceiver,0);assert.equal(mapping.shadowDiag['aria-pressed'],'false');
mapping.shadowDiag.onclick();flush();assert.equal(captured.uniforms.correctReceiver,1);assert.equal(mapping.shadowDiag['aria-pressed'],'true');
const out={corrected_shadows_default:true,legacy_toggle_and_return:true,optional_shadow_diagnostic_toggle:true,source_glb_sha256:hash,glb_embedded_byte_identical:true,external_asset_urls:0,
 camera_matrices_tested:cameras.length,max_abs_float32_view_projection_error:worst,drag_zoom_reset_albedo_state_checks:true,
 indexed_draw_parameters_match_glb:true,renderer_parity:'Reference camera views rendered using real Mesa EGL GLES3 with the same GLSL and final model. Viewer JS/interaction tests ran under Node VM with a recording WebGL2 interface; browser/device presentation is not covered by this test.'};
const dest=path.join(dir,'qa','viewer_checks.json');fs.mkdirSync(path.dirname(dest),{recursive:true});fs.writeFileSync(dest,JSON.stringify(out,null,2)+'\n');console.log(JSON.stringify(out));
