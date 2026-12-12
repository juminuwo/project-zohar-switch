// Private boot fixture from a local strace -f -y -s 0 -e trace=pread64 run.
// Keep the original catalog so lookups match. Omitted chunks fail bounds
// checks. These fixtures must never replace the user's complete packs.
const fs=require('fs'), z=require('zlib');
const root='build/reference/data/x2', dest='build/nx/'+(process.argv.includes('--battle')?'battle-romfs':process.argv.includes('--field')?'field-romfs':'romfs');
fs.mkdirSync(dest,{recursive:true});
const ranges=new Map(), pending=new Map();
for(const file of process.argv.slice(2)) {
  if(file==='--field'||file==='--battle')continue;
  for(let line of fs.readFileSync(file,'utf8').split('\n')){
    const tid=line.split(' ')[0];
    if(line.includes('<unfinished ...>')) {pending.set(tid,line.split(' <unfinished')[0]);continue;}
    if(line.includes('pread64 resumed>')) line=pending.get(tid)+line.split('resumed>')[1];
    const match=line.match(/pread64\(\d+<.*\/([^/]+\.zpk)>, .*, (\d+), (\d+)\) = (\d+)/);
    if(!match)continue;
    const [,name,,offset,count]=match;
    if(!ranges.has(name))ranges.set(name,new Set());
    ranges.get(name).add(+offset);
  }
}
for(const name of ['main.zpk','disc1.zpk','disc2.zpk','render.zpk']){
  const offsets=ranges.get(name);
  if(!offsets?.size)throw Error('missing trace '+name);
  const fd=fs.openSync(root+'/'+name,'r');
  function read(pos,n){
    const b=Buffer.alloc(n);
    if(fs.readSync(fd,b,0,n,pos)!==n)throw Error('Short read');
    return b;
  }
  const h=read(0,64);
  const index=z.zstdDecompressSync(read(Number(h.readBigUInt64LE(16)),Number(h.readBigUInt64LE(24))));
  const parts=[h];
  let size=64;
  for(let i=0;i<Number(h.readBigUInt64LE(32));i++){
    let p=Number(index.readBigUInt64LE(64*i+24));
    for(let j=0;j<index.readUInt32LE(64*i+32);j++,p+=12){
      const old=Number(index.readBigUInt64LE(p)), len=index.readUInt32LE(p+8)&0x7fffffff;
      if(offsets.has(old)){
        parts.push(read(old,len));
        index.writeBigUInt64LE(BigInt(size),p);
        size+=len;
      } else index.writeBigUInt64LE(0xffffffffffffffffn,p);
    }
  }
  const packed=z.zstdCompressSync(index);
  h.writeBigUInt64LE(BigInt(size),16);
  h.writeBigUInt64LE(BigInt(packed.length),24);
  parts.push(packed);
  fs.writeFileSync(dest+'/'+name,Buffer.concat(parts),{mode:0o600});
  fs.closeSync(fd);
  console.log(name,size+packed.length);
}
fs.copyFileSync('build/dev/app/x2.project.zpk',dest+'/x2.project.zpk');
fs.cpSync('build/dev/app/lang',dest+'/lang',{recursive:true});
