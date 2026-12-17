// SPDX-License-Identifier: GPL-3.0-or-later
// Offline development tool; no changes to the installed diagnostics format.
import fs from 'node:fs';
import assert from 'node:assert/strict';
import { pathToFileURL } from 'node:url';

const counters=['packets','submitted','underruns','droppedFrames','captureErrors','submitErrors','queueFull','gapFrames','discontinuity'];
const maxima=['maxProcessUs','maxRouteUs','maxLoopUs','maxBridgeAgeMs'];
const cpu='helperCpuPctOfOneCore';
const required=[...counters,...maxima,cpu];

export function parseDiagnostics(text) {
    const rows=[];
    let previous=0;
    for(const line of text.split(/\r?\n/)){
        const header=/^\[diag \d{2}:\d{2}:\d{2}\.\d{3} \+(\d+) ms\] /.exec(line);
        if(!header)continue;
        const end=Number(header[1]);
        if(!Number.isSafeInteger(end)||end<=previous)throw Error('Repeated/reset diagnostic clock: provide one fresh capture per file.');
        const fields=Object.fromEntries([...line.matchAll(/\b([A-Za-z][A-Za-z0-9]*)=(-?\d+(?:\.\d+)?)(?=\s|$)/g)].map(m=>[m[1],Number(m[2])]));
        if(required.some(k=>!Number.isFinite(fields[k]))||
            [...counters,...maxima].some(k=>!Number.isSafeInteger(fields[k])||fields[k]<0))
            throw Error('Incomplete diagnostic interval; use the full SpotifySpatialAudio.log.');
        rows.push({start:previous,end,fields});
        previous=end;
    }
    if(!rows.length)throw Error('No audio diagnostic intervals found.');
    if(rows[0].end>12000)throw Error('Log appears truncated or initial interval is unusually long; record a fresh capture.');
    return {rows,routeAborts:[...text.matchAll(/\[diag\] route_abort /g)].length};
}

function summarize(run,start,end) {
    const rows=run.rows.filter(r=>r.start>=start&&r.end<=end);
    const durationMs=rows.reduce((sum,r)=>sum+r.end-r.start,0);
    if(durationMs<30000)throw Error('Need at least 30 seconds of complete intervals after warm-up in each capture.');
    const totals=Object.fromEntries(counters.map(k=>[k,rows.reduce((sum,r)=>sum+r.fields[k],0)]));
    const max=Object.fromEntries(maxima.map(k=>[k,Math.max(...rows.map(r=>r.fields[k]))]));
    // CPU is an interval percentage of one core, rounded by the helper.
    // Ignore unavailable samples (-1), and disclose the covered duration.
    const valid=rows.filter(r=>r.fields[cpu]>=0);
    const cpuMs=valid.reduce((sum,r)=>sum+r.end-r.start,0);
    const weighted=valid.reduce((sum,r)=>sum+r.fields[cpu]*(r.end-r.start),0);
    return {intervals:rows.length,startMs:rows[0].start,endMs:rows.at(-1).end,durationMs,
        helperCpuPctOfOneCore:cpuMs?weighted/cpuMs:null,cpuCoverageMs:cpuMs,
        maxProcessUs:max.maxProcessUs,maxRouteUs:max.maxRouteUs||null,
        maxLoopUs:max.maxLoopUs,maxBridgeAgeMs:max.maxBridgeAgeMs,
        totals,perMinute:Object.fromEntries(counters.map(k=>[k,totals[k]*60000/durationMs])),
        routeAbortsInFullLog:run.routeAborts};
}

export function compareDiagnostics(baseline,candidate,warmupMs=10000) {
    if(!Number.isSafeInteger(warmupMs)||warmupMs<0)throw Error('Warm-up must be a nonnegative integer in milliseconds.');
    const a=parseDiagnostics(baseline),b=parseDiagnostics(candidate);
    const commonEnd=Math.min(a.rows.at(-1).end,b.rows.at(-1).end);
    const before=summarize(a,warmupMs,commonEnd),after=summarize(b,warmupMs,commonEnd);
    const pct=(x,y)=>x===null||y===null||x===0?null:(y-x)*100/x;
    return {warmupMs,commonEndMs:commonEnd,before,after,
        changePercent:{
            helperCpuPctOfOneCore:pct(before.helperCpuPctOfOneCore,after.helperCpuPctOfOneCore),
            maxProcessUs:pct(before.maxProcessUs,after.maxProcessUs),
            maxRouteUs:pct(before.maxRouteUs,after.maxRouteUs),
            droppedFramesPerMinute:pct(before.perMinute.droppedFrames,after.perMinute.droppedFrames),
            underrunsPerMinute:pct(before.perMinute.underruns,after.perMinute.underruns)},
        warnings:[
            ...(before.cpuCoverageMs!==before.durationMs||after.cpuCoverageMs!==after.durationMs?['CPU coverage incomplete; do not infer a CPU improvement.']:[]),
            ...(Math.abs(before.durationMs-after.durationMs)>1000?['Complete-interval durations differ; compare normalized rates, not raw totals.']:[]),
            ...(before.routeAbortsInFullLog||after.routeAbortsInFullLog?['Routing abort detected; review safety and repeat a clean capture.']:[]),
            ...(after.perMinute.underruns>before.perMinute.underruns||after.perMinute.droppedFrames>before.perMinute.droppedFrames||after.perMinute.captureErrors>before.perMinute.captureErrors||after.perMinute.submitErrors>before.perMinute.submitErrors?['Audio error/dropout rate increased; investigate before release.']:[]),
            'CPU covers the spatial audio helper only, not the game or metadata process. Timing values are worst observed interval maxima, not averages.',
            'A zero baseline has no meaningful percentage change. Check the raw rates and totals.'
        ]};
}

export function selfTest() {
    const line=(end,cpuValue,overrides={})=>{
        const fields={...Object.fromEntries(counters.map(k=>[k,0])),packets:500,submitted:500,
            maxProcessUs:100,maxRouteUs:200,maxLoopUs:10000,maxBridgeAgeMs:55,[cpu]:cpuValue,...overrides};
        return '[diag 12:00:00.000 +'+end+' ms] '+Object.entries(fields).map(([k,v])=>k+'='+v).join(' ');
    };
    const fixture=(cpuValue,extra={})=>Array.from({length:14},(_,i)=>line((i+1)*5000,cpuValue,extra)).join('\n');
    const a=fixture(2),b=fixture(1,{maxProcessUs:90,maxRouteUs:180});
    const result=compareDiagnostics(a,b);
    assert.equal(result.before.durationMs,60000);
    assert.equal(result.after.helperCpuPctOfOneCore,1);
    assert.equal(result.changePercent.helperCpuPctOfOneCore,-50);
    assert.equal(result.changePercent.maxProcessUs,-10);
    assert.equal(result.changePercent.maxRouteUs,-10);
    assert.equal(result.changePercent.underrunsPerMinute,null);
    assert.equal(result.after.totals.packets,6000);
    assert.equal(compareDiagnostics(a,fixture(1,{underruns:1})).after.perMinute.underruns,12);
    assert(compareDiagnostics(a,fixture(1,{underruns:1})).warnings.some(s=>s.includes('dropout')));
    assert.equal(compareDiagnostics(a,fixture(-1)).after.helperCpuPctOfOneCore,null);
    assert.equal(compareDiagnostics(a,fixture(1,{maxRouteUs:0})).after.maxRouteUs,null);
    assert.throws(()=>parseDiagnostics(a+'\n'+line(5000,1)),/reset/);
    assert.throws(()=>parseDiagnostics('[diag 12:00:00.000 +5000 ms] packets=1'),/Incomplete/);
    assert.throws(()=>compareDiagnostics(a,line(5000,1)),/30 seconds/);
    assert.throws(()=>parseDiagnostics(line(15000,1)),/truncated/);
    assert.throws(()=>compareDiagnostics(a,b,-1),/Warm-up/);
    return 'Diagnostics comparison: 16 assertions passed (synthetic fixtures, not a hardware benchmark).';
}

if(process.argv[1]&&import.meta.url===pathToFileURL(process.argv[1]).href){
    try{
        if(process.argv[2]==='--self-test')console.log(selfTest());
        else{
            if(process.argv.length!==4)throw Error('Usage: node tools/compare-audio-diagnostics.mjs alpha3.log alpha4.log');
            console.log(JSON.stringify(compareDiagnostics(fs.readFileSync(process.argv[2],'utf8'),fs.readFileSync(process.argv[3],'utf8')),null,2));
        }
    }catch(error){console.error(error.message);process.exitCode=1;}
}
