const net=require('node:net');
const until=Date.now()+45000;
function open(){
  const socket=net.connect(28773,require('./network.cjs')().target);
  let data=false;
  socket.setTimeout(120000,()=>socket.destroy(Error('no log output')));
  socket.on('data',chunk=>{data=true;process.stdout.write(chunk)});
  socket.on('error',error=>{if(data)console.error(error.message)});
  socket.on('close',()=>{
    if(!data){
      if(Date.now()<until)setTimeout(open,500);
      else {console.error('No diagnostic connection');process.exitCode=1}
    }
  });
}
open();
