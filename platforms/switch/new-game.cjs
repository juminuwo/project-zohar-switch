// ZRC1 input for the Japanese New Game sequence. Select No at the clear-data prompt.
const fs = require('node:fs');
const presses = [[600,8],[740,32],[800,8192],[990,32],[1050,8192],[1250,32],[1400,8192]];
const recording = Buffer.alloc(84+34*1800);
recording.write("ZRC1");
recording.writeUInt32LE(1,4);
recording.write("x2",8);
recording.writeUInt32LE(59940,16);
for (let frame=0; frame<1800; frame++) {
    const p=84+34*frame;
    recording.fill(128,p+2,p+6);
    recording[p+14]=1;
    recording[p+15]=0x73;
    for (const [start,code] of presses)
        if (frame>=start && frame<start+4) recording.writeUInt16LE(code,p);
}
fs.writeFileSync('build/nx/new-game.zrec',recording);
