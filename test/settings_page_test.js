// Exercise the embedded page without a board: node test/settings_page_test.js
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync('include/settings_page.h', 'utf8').match(/<script>([\s\S]*?)<\/script>/)[1];
const elements = {};
const get = id => elements[id] ||= {value: '', textContent: '', disabled: true};
let fail = false;
let payload = {tsl:{raw:80,lux:100,status:'Valid'}, veml:{raw:null,lux:null,status:'Missing'},
  exposure:'ISO 100 / f/2.8', settings:{tsl:1.25,veml:1,sleep:120}};
const context = vm.createContext({
  document:{getElementById:get,addEventListener:()=>{}},
  fetch:async () => { if(fail) throw Error('Network error'); return {ok:true,json:async()=>payload}; },
  setInterval:()=>{}, Date, URLSearchParams,
});
vm.runInContext(source,context);
(async () => {
  await vm.runInContext('refresh()',context);
  assert.equal(get('tr').textContent,'80.00');
  assert.equal(get('tc').textContent,'100.00');
  assert.equal(get('vr').textContent,'Missing');
  assert.equal(get('save').disabled,false);
  get('tsl').value='2.5';
  await vm.runInContext('refresh()',context);
  assert.equal(get('tsl').value,'2.5','Live refresh must not overwrite unsaved edits');
  assert.equal(vm.runInContext("shutterSeconds('1/250')",context),0.004);
  assert.equal(vm.runInContext("shutterSeconds('0.004')",context),0.004);
  assert.equal(vm.runInContext("shutterSeconds('2')",context),2);
  for(const text of ['','1/0','0','-1','1/250junk','Infinity','1/2/3'])
    assert.throws(()=>vm.runInContext(`shutterSeconds(${JSON.stringify(text)})`,context));
  // ISO 400, f/2.8, 1/250 corresponds to 1225 lux in the firmware model.
  assert.ok(Math.abs(vm.runInContext('cameraFactor(400,2.8,1/250,53.45)',context)-1225/53.45)<1e-10);
  assert.ok(Math.abs(vm.runInContext('cameraFactor(100,4,2,20)',context)-1)<1e-10);
  for(const args of ['0,4,1,100','100,4,1,0','100,-4,1,100','100,4,1,NaN','100,4,1,0.001','100.5,4,1,100'])
    assert.throws(()=>vm.runInContext(`cameraFactor(${args})`,context));
  await get('capture').onclick();
  // A later live sample must not replace the captured reference.
  payload.tsl={raw:160,lux:200,status:'Valid'};
  await vm.runInContext('refresh()',context);
  get('cameraSensor').value='tsl';get('cameraIso').value='100';
  get('cameraAperture').value='4';get('cameraShutter').value='0.5';
  get('cameraCalculate').onclick();
  assert.equal(get('tsl').value,1,'Use captured 80 lux, not current 160 lux');
  get('cameraCalculate').onclick();
  assert.equal(get('tsl').value,1,'Repeating calibration must not compound factors');
  assert.match(get('cameraResult').textContent,/Not saved yet/);
  get('cameraSensor').value='veml';
  get('cameraCalculate').onclick();
  assert.match(get('cameraResult').textContent,/no valid captured reading/);
  fail=true;
  await get('capture').onclick();
  assert.equal(get('cameraCalculate').disabled,true,'Failed capture invalidates previous reference');
  await vm.runInContext('refresh()',context);
  assert.match(get('exposure').textContent,/Disconnected/);
  context.fetch=async()=>({ok:false,text:async()=>'Invalid factor'});
  await assert.rejects(vm.runInContext("action('/api/settings')",context),/Invalid factor/);
  assert.equal(get('message').textContent,'Invalid factor');
  // Exercise the complete camera-save POST and read-back, not just the calculator.
  let posts=0;
  payload={tsl:{raw:53.45,lux:53.45,status:'Valid'},veml:{raw:60,lux:60,status:'Valid'},
    active:'VEML7700',exposure:'ISO 100 / f/4',settings:{tsl:1,veml:1,sleep:120}};
  context.fetch=async(path,options={})=>{
    if(path==='/api/settings'){
      posts++;
      const b=options.body;
      payload.settings={tsl:Number(b.get('tsl')),veml:Number(b.get('veml')),sleep:Number(b.get('sleep')),
        cameraSensor:b.get('cameraSensor')==='tsl'?1:2,cameraIso:Number(b.get('cameraIso')),
        cameraAperture:Number(b.get('cameraAperture')),cameraSeconds:Number(b.get('cameraSeconds'))};
      payload.tsl.lux=payload.tsl.raw*payload.settings.tsl;
      payload.veml.lux=payload.veml.raw*payload.settings.veml;
      return {ok:true,text:async()=>'Settings saved'};
    }
    return {ok:true,json:async()=>payload};
  };
  await vm.runInContext('loaded=false;refresh()',context);
  await get('capture').onclick();
  get('cameraSensor').value='tsl';get('cameraIso').value='400';
  get('cameraAperture').value='2.8';get('cameraShutter').value='1/250';
  // Generic save must not silently ignore camera edits.
  await get('settings').onsubmit({preventDefault(){}});
  assert.equal(posts,0);
  assert.match(get('message').textContent,/Use Save camera calibration/);
  await get('cameraSave').onclick();
  assert.equal(posts,1);
  assert.equal(payload.settings.cameraSeconds,0.004);
  assert.equal(payload.settings.cameraSensor,1);
  assert.equal(payload.settings.veml,1,'Do not recalibrate the other sensor');
  assert.match(get('cameraResult').textContent,/reference saved/);
  assert.match(get('cameraComparison').textContent,/Live at those settings: 1\/250.0 s/);
  payload.cameraShutter='1/250 s';
  await vm.runInContext('refresh()',context);
  assert.match(get('cameraComparison').textContent,/Live at those settings: 1\/250 s/);
  assert.match(get('exposure').textContent,/VEML7700/,'Show automatic sensor separately');
  // Reopening restores the reference; no stale sample is persisted.
  get('cameraShutter').value='';
  await vm.runInContext('loaded=false;captured=null;refresh()',context);
  assert.equal(get('cameraShutter').value,'0.004');
  assert.equal(get('cameraIso').value,400);
  assert.equal(get('cameraSave').disabled,true);
  // Failed device save must not report success or clear the staged calibration.
  await get('capture').onclick();
  context.fetch=async()=>({ok:false,text:async()=>'Could not save settings'});
  await get('cameraSave').onclick();
  assert.match(get('cameraResult').textContent,/Could not save settings/);
  assert.ok(vm.runInContext('pendingCamera!==null',context));
  console.log('Settings page checks passed');
})().catch(e=>{console.error(e);process.exitCode=1;});
