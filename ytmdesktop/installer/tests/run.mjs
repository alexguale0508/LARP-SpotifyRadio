import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import {fileURLToPath} from 'node:url';
import assert from 'node:assert/strict';
import {deflateSync,inflateSync} from 'node:zlib';
import {execFileSync} from 'node:child_process';
import {prepareWkttLogo} from '../../../tools/prepare-wktt-logo.mjs';
process.chdir(fileURLToPath(new URL('..',import.meta.url)));
const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'ytmr-fixture-'));
try {
 const names=['YTMusicSpatialAudio.exe','YTMusicRadioMetadata.exe','zYTMusicRadioTrial.dll','YTMusicRadio.ini','Configure Audio.cmd'];
 const exe=path.join(tmp,'verify.exe');
 execFileSync('mcs',['Engine.cs','Artwork.cs','tests/Fixture.cs','-out:'+exe,'-resource:art/station.tile,station.tile',...names.map(n=>'-resource:../build/mods/'+n+','+n)],{stdio:'inherit'});
 const input=path.join(tmp,'input.bin');
 const raw=Buffer.alloc(65536);
 for(let i=0;i<raw.length;i++)raw[i]=((i*733)^i>>4)&255;
 const prefix=Buffer.alloc(512);prefix.write('RDS5');prefix.writeUInt32LE(5,4);
 const packed=deflateSync(raw),pad=(256-packed.length%256)%256;
 const end=prefix.length+packed.length+pad;
 [[1,0],[0x20000002,10336+(pad<<20)],[end/256,10340],[end/256+1,10341]].forEach(([a,b],i)=>{
    prefix.writeUInt32LE(a,24+i*8);prefix.writeUInt32LE(b,28+i*8);
 });
 const tail=Buffer.alloc(512,67);
 fs.writeFileSync(input,Buffer.concat([prefix,packed,Buffer.alloc(pad),tail]));
 execFileSync('mono',[exe,tmp],{stdio:'inherit'});
 const unpack=(p)=>{
   const b=fs.readFileSync(p),end=(b.readUInt32LE(40)&0x3ffffff)*256,pad=b.readUInt32LE(36)>>>20;
   assert.equal(b.readUInt32LE(48),end/256+1);
   assert.deepEqual(b.subarray(end),tail);
   return inflateSync(b.subarray(512,end-pad));
 };
 const golden=Buffer.from(raw);
 fs.readFileSync('art/station.tile').copy(golden,8192);
 for(const dir of ['root test','bin test'])assert.deepEqual(unpack(path.join(tmp,dir,'output.bin')),golden);
 const rgb=path.join(tmp,'icon.rgb'),ref=path.join(tmp,'reference.bin');
 const sharp=(await import('sharp')).default;
 fs.writeFileSync(rgb,await sharp('art/station.png').flatten({background:'#000'}).removeAlpha().raw().toBuffer());
 prepareWkttLogo(input,rgb,ref);
 assert.deepEqual(unpack(ref),golden);
 console.log('Independent Node inflate, surrounding bytes, rebased offsets, upstream encoder equivalence PASS');
}finally{fs.rmSync(tmp,{recursive:true,force:true});}
