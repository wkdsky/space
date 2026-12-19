const sharp=require('sharp')
// Only re-encode embedded texture streams in the web copy. Keep the original mesh bytes.
module.exports=async function webGLB(bytes,resolution){
  const jsonSize=bytes.readUInt32LE(12), data=bytes.subarray(28+jsonSize)
  const doc=JSON.parse(bytes.subarray(20,20+jsonSize))
  if(!doc.images?.length)return bytes
  const pieces=[], patches=[]
  const albedo=new Set(doc.materials.map(m=>doc.textures[m.pbrMetallicRoughness?.baseColorTexture?.index]?.source))
  for(const [i,img] of doc.images.entries()){
    const view=doc.bufferViews[img.bufferView]
    if(view.buffer!==0||view.extensions)throw Error('Unexpected encoded texture view')
    const start=view.byteOffset||0,end=start+view.byteLength
    const side=albedo.has(i)?resolution:Math.min(1024,resolution)
    const image=sharp(data.subarray(start,end)).resize({width:side,height:side,fit:'inside',withoutEnlargement:true})
    const alpha=(await image.metadata()).hasAlpha
    const payload=await (alpha?image.png():image.jpeg({quality:albedo.has(i)?91:88,chromaSubsampling:'4:4:4'})).toBuffer()
    img.mimeType=alpha?'image/png':'image/jpeg'
    patches.push({start,end,payload,view})
  }
  let pos=0,delta=0
  patches.sort((a,b)=>a.start-b.start)
  for(const p of patches){
    const len=p.payload.length
    const pad=(p.end-p.start-len)&3
    pieces.push(data.subarray(pos,p.start),p.payload,Buffer.alloc(pad))
    pos=p.end
    p.view.byteLength=len
    p.delta=len+pad-p.end+p.start
    delta+=p.delta
  }
  pieces.push(data.subarray(pos))
  for(const v of doc.bufferViews){
    for(const ref of [v,v.extensions?.EXT_meshopt_compression]){
      if(ref?.buffer!==0)continue
      const off=ref.byteOffset||0
      ref.byteOffset=off+patches.filter(p=>p.end<=off).reduce((s,p)=>s+p.delta,0)
    }
  }
  doc.buffers[0].byteLength+=delta
  const bin=Buffer.concat(pieces),json=Buffer.from(JSON.stringify(doc)),padded=Buffer.alloc((json.length+3)&~3,32)
  json.copy(padded)
  const header=Buffer.alloc(20),chunk=Buffer.alloc(8)
  header.write('glTF');header.writeUInt32LE(2,4);header.writeUInt32LE(28+padded.length+bin.length,8)
  header.writeUInt32LE(padded.length,12);header.write('JSON',16)
  chunk.writeUInt32LE(bin.length,0);chunk.write('BIN',4)
  return Buffer.concat([header,padded,chunk,bin])
}
