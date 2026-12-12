// Report measured presentation intervals separately from logic counts.
const fs=require('node:fs');
for(const file of process.argv.slice(2)){
 const rows=[];
 const text=fs.readFileSync(file,'utf8');
 for (const match of text.matchAll(/stats: t=(\d+)s turns=(\d+) pictures=(\d+) logic=(\d+) turn-ms avg=([\d.]+) max=([\d.]+).*?present-ms avg=([\d.]+) min=[\d.]+ p50=([\d.]+) p99=([\d.]+)/g)){
  const [,t,turns,pictures,logic,ms,max,present,p50,p99]=match.map(Number);
  rows.push({t,turns,pictures,logic,ms,max,present,p50,p99});
 }
 console.log(file,rows.length,'samples');
 if(!rows.length)continue;
 const avg=(a,key)=>a.reduce((n,r)=>n+r[key],0)/a.length;
 const median=a=>a.sort((a,b)=>a-b)[a.length>>1];
 for(const [name,a] of [['all',rows],['after 2s',rows.slice(1)]]){
  if(!a.length)continue;
  const fps=1000*avg(a,'pictures')/avg(a.map(r=>({length:r.turns*r.ms})),'length');
  console.log(name, fps.toFixed(2),'FPS weighted, median interval FPS',median(a.map(r=>1000/r.present)).toFixed(2),
     'samples at >=29.5',a.filter(r=>1000/r.present>=29.5).length+'/'+a.length,'worst turn',Math.max(...a.map(r=>r.max)),'ms');
 }
 console.log(rows.map(r=>r.t+':'+(1000/r.present).toFixed(1)).join(' '));
}
