import { copyFileSync, mkdirSync, readFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { crc32 } from 'node:zlib';
import assert from 'node:assert/strict';

mkdirSync('public/files',{recursive:true});
copyFileSync('src/assets/chip.svg','public/chip.svg');
for (const [name,source] of Object.entries({
  'main-schematic': 'RA8T2_MAIN_V10原理图',
  'main-layout': 'RA8T2_MAIN_V10位号图',
  'core-schematic': 'RA8T2_V10',
  'core-layout': 'RA8T2_V10位号图',
})) copyFileSync('../hardware/v1.0/'+source+'.pdf','public/files/'+name+'.pdf');
copyFileSync('connector-pins.csv','public/files/connector-pins.csv');

// Match the five tested images, not arbitrary files from a build directory.
const tested = {'main.uf2':0x7ec6219b,'micro-ros.uf2':0xbe33f70b,'dual-core.uf2':0x683ff04f,
                'zephyr.uf2':0x37a336bb,'px4.uf2':0xdd064b18};
const digests = readFileSync('firmware-v1/SHA256SUMS','utf8').trim().split(/\r?\n/);
function checkUF2(data,expected) {
  const count=data.length/512;
  assert(Number.isInteger(count) && count>=1 && count<=1536);
  const parts=[];
  for (let i=0;i<count;i++) {
    const block=data.subarray(i*512,(i+1)*512);
    assert.deepEqual(Array.from({length:8},(_,k)=>block.readUInt32LE(k*4)),
      [0x0a324655,0x9e5d5157,0,0x02010000+i*256,256,i,count,count*256]);
    assert.equal(block.readUInt32LE(508),0x0ab16f30);
    parts.push(block.subarray(32,288));
  }
  const img=Buffer.concat(parts), tag=img.subarray(-16), length=tag.readUInt32LE(8);
  assert.equal(tag.toString('ascii',0,4),'MRC1');
  assert.equal(tag.readUInt32LE(4),0x02010000);
  assert(length>8 && length<=img.length-16);
  assert.equal(tag.readUInt32LE(12),expected);
  assert.equal(crc32(img.subarray(0,length)),expected);
  const sp=img.readUInt32LE(0), pc=img.readUInt32LE(4);
  assert(sp>0x22000000 && sp<=0x22080000 && sp%8===0);
  assert(pc%2===1 && pc>0x02010000 && pc-1<0x02010000+length);
}
for (const name of [...Object.keys(tested),'mrc-boot.hex']) {
  const data=readFileSync('firmware-v1/'+name);
  const hash=createHash('sha256').update(data).digest('hex');
  assert(digests.includes(hash+'  '+name),'Unexpected firmware digest for '+name);
  if (name in tested) checkUF2(data,tested[name]);
  copyFileSync('firmware-v1/'+name,'public/files/'+name);
}
for (const name of ['SHA256SUMS','THIRD-PARTY.txt']) copyFileSync('firmware-v1/'+name,'public/files/'+name);
