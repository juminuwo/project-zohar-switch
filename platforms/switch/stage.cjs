const fs=require('fs'),crypto=require('crypto'),net=require('net'),cp=require('child_process');
const names=['main.zpk','render.zpk','disc1.zpk','disc2.zpk'];
const base='build/reference/data/x2/';
const files=names.map(n=>base+n),sizes=files.map(f=>fs.statSync(f).size);
const random=()=>crypto.randomBytes(16).toString('hex');
const key=random(),reply=random();
const hashes=fs.readFileSync('build/nx/full.sha256','utf8').trim().split('\n');
if(hashes.length!==4)throw Error('need four hashes');
const table=hashes.map((line,i)=>{
 const [hash,file]=line.split('  ');
 if(file!==files[i]||!(/^[0-9a-f]{64}$/).test(hash))throw Error('bad manifest');
 return '{"'+names[i]+'",'+sizes[i]+'ULL,{'+[...Buffer.from(hash,'hex')].join(',')+'}}';
});
fs.writeFileSync('build/nx/packs.h','static const char key[]="'+key+'",reply[]="'+reply+'";\nstatic const struct Pack packs[]={'+table.join(',\n')+'};\n',{mode:0o600});
cp.execFileSync('platforms/switch/stage-build',[],{stdio:'inherit'});
const start=Date.now();
function connect(){
 const s=net.connect(28772,require('./network.cjs')().target);
 let auth=false,connected=false,pending='',idx=0,stream;
 s.setTimeout(180000,()=>s.destroy(Error('timeout')));
 s.on('connect',()=>{connected=true;s.write(key)});
 s.on('data',buf=>{
  pending+=buf.toString('ascii');
  if(!auth){
   if(pending.length<32)return;
   if(pending.slice(0,32)!==reply)throw Error('receiver mismatch');
   auth=true;pending=pending.slice(32);
  }
  while(pending.includes('\n')){
   const line=pending.slice(0,pending.indexOf('\n'));
   pending=pending.slice(line.length+1);
   console.log(new Date().toISOString(),line);
   const [cmd,num,count]=line.split(' '),offset=Number(count);
   if(num!==String(idx)||idx>=4||!Number.isSafeInteger(offset)||offset<0||offset>sizes[idx])throw Error('transfer failed');
   if(cmd==='GET'){
    if(stream)throw Error('duplicate request');
    if(offset<sizes[idx]){
     stream=fs.createReadStream(files[idx],{start:offset,highWaterMark:512*1024});
     stream.pipe(s,{end:false});
    }
   } else if(cmd==='OK'&&offset===sizes[idx]){
    stream=null;idx++;
    if(idx===4){console.log('Verified all four packs');s.end();}
   } else if(!['PROGRESS','VERIFY'].includes(cmd))throw Error('unexpected response');
  }
 });
 s.on('error',err=>{if(connected)console.error(err.message)});
 s.on('close',()=>{
  if(stream)stream.destroy();
  if(!connected&&Date.now()-start<35000)setTimeout(connect,600);
  else if(idx!==4){console.error('Incomplete transfer');process.exitCode=1;}
 });
}
connect();
