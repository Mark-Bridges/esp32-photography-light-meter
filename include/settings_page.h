#pragma once

const char SETTINGS_PAGE[] PROGMEM = R"HTML(
<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Light meter settings</title>
<style>
body{font:16px system-ui;background:#10151b;color:#edf2f7;max-width:640px;margin:auto;padding:24px}
h1{font-size:28px}section{background:#1b2530;padding:20px;border-radius:12px;margin:18px 0}
label{display:block;margin:18px 0 6px}input,button,select{font:inherit;padding:12px;border-radius:6px;border:1px solid #7790a5}
input{width:90%;background:#10151b;color:white}button{cursor:pointer;margin:12px 8px 0 0;background:#bce7cf;color:#10251b}
p{line-height:1.5}small{color:#b8c8d8}#message{min-height:24px}table{width:100%;text-align:left}td,th{padding:8px 0}
.exposure-controls{display:flex;gap:18px;flex-wrap:wrap;margin-top:16px}.exposure-value{font-size:26px;font-weight:600}#shutterOffset{display:block;font-size:14px;font-weight:400;margin-top:4px}
</style>
<h1>Light meter</h1><p>Calibration &amp; power <small>UI 3</small></p>
<section><h2>Live readings</h2>
<table><tr><th>Sensor</th><th>Uncalibrated lux</th><th>Calibrated lux</th></tr>
<tr><td>TSL2561</td><td id="tr">—</td><td id="tc">—</td></tr>
<tr><td>VEML7700</td><td id="vr">—</td><td id="vc">—</td></tr></table>
<div class="exposure-controls"><span class="exposure-value" id="meterIso"></span><span class="exposure-value" id="meterAperture"></span><div><span class="exposure-value" id="meterShutter"></span><span id="shutterOffset"></span></div></div>
<p id="exposure">Waiting for meter…</p><p id="cameraComparison">No saved camera reference.</p><small>The stop difference compares the displayed shutter with the unrounded metered exposure: + means more exposure (over), − means less (under). The camera comparison uses the saved reference sensor and camera settings. Readings refresh every second.</small></section>
<section><h2>Calibrate with Camera</h2>
<p>Enter the camera's settings, keep the meter in the same steady light, then save. Both sensors are read and calibrated automatically.</p>
<details><summary>How to compare with a camera</summary><p>Use a matte photographic grey card, fixed ISO, zero exposure compensation and no flash. Meter the card with the camera. Place this meter at the card with its final diffuser facing the camera, without shading it. Keep the light steady until saving finishes.</p></details>
<label for="cameraIso">Camera ISO (actual value)</label><input id="cameraIso" type="number" min="1" step="1" value="400">
<label for="cameraAperture">Camera aperture (f-number)</label><input id="cameraAperture" type="number" min="0.1" step="any" value="2.8">
<label for="cameraShutter">Camera shutter time (seconds or fraction)</label><input id="cameraShutter" type="text" placeholder="1/250, 0.004, or 2" autocomplete="off">
<button type="button" id="cameraSave" disabled>Save camera calibration</button>
<p id="cameraResult" role="status"></p>
<small>A confirmation appears after saving. Any sensor without a valid reading is listed as unchanged.</small>
</section>
<form id="settings"><section><details><summary>Advanced: calibration factors / lux reference</summary>
<p>Use the camera method above, or enter a factor from a trusted lux reference: factor = reference lux ÷ uncalibrated lux. Larger factors give shorter exposures. Check both sensors at several light levels.</p>
<label for="tsl">TSL2561 factor</label><input id="tsl" name="tsl" type="number" min="0.01" max="100" step="any" required>
<label for="veml">VEML7700 factor</label><input id="veml" name="veml" type="number" min="0.01" max="100" step="any" required>
<small>1.0 means no correction. Allowed range: 0.01–100. Values apply after saving.</small>
</details></section><section><h2>Power</h2>
<label for="sleep">Sleep after inactivity (seconds)</label><input id="sleep" name="sleep" type="number" min="0" max="3600" step="1" required>
<p>Use 15–3600 seconds, or 0 to disable. Buttons restart the timer; changing light does not. Automatic sleep pauses while settings are open.</p>
<p>Press RST to restart the meter after sleep. Sleep reduces consumption but does not disconnect the battery.</p>
</section><button id="save" disabled>Save settings</button></form>
<button type="button" id="close">Close Wi-Fi &amp; return to meter</button>
<button type="button" id="sleepNow">Sleep now</button>
<p id="message" role="status"></p><small>Wi-Fi closes after 10 minutes without a button press or page action. Live refresh does not extend this.</small>
<script>
const $=id=>document.getElementById(id);let loaded=false,stopped=false;
let captured=null,pendingCamera=null,savedCameraSignature='';
function cameraSignature(){return ['cameraIso','cameraAperture','cameraShutter'].map(id=>$(id).value).join('|');}
function timeText(seconds){return seconds<1?'1/'+(1/seconds).toFixed(1)+' s':Number(seconds.toPrecision(4))+' s';}
function offsetText(stops){
 if(!Number.isFinite(stops))return 'Stop difference unavailable';
 const rounded=Math.round(stops*10)/10;
 return rounded===0?'0.0 stop (on target)':(rounded>0?'+':'')+rounded.toFixed(1)+' stop ('+(rounded>0?'over':'under')+')';
}
function comparisonText(d){
 const c=d.settings;if(!c.cameraSensor)return 'No saved camera reference.';
 const name=c.cameraSensor===1?'TSL2561':'VEML7700',s=c.cameraSensor===1?d.tsl:d.veml;
 const label='Saved camera reference: '+name+', ISO '+c.cameraIso+', f/'+c.cameraAperture+', target '+timeText(c.cameraSeconds)+'. ';
 if(s.status!=='Valid'||!Number.isFinite(s.lux)||s.lux<=0)return label+'Live comparison unavailable: '+s.status;
 const actual=250*c.cameraAperture*c.cameraAperture/(c.cameraIso*s.lux);
 return label+'Live at those settings: '+(d.cameraShutter||timeText(actual))+'. '+Math.abs(Math.log2(actual/c.cameraSeconds)).toFixed(2)+' stops '+(actual>=c.cameraSeconds?'longer':'shorter')+' than reference (unrounded).';
}
function shutterSeconds(text){
 const match=text.trim().match(/^(\d+(?:\.\d*)?|\.\d+)(?:\s*\/\s*(\d+(?:\.\d*)?|\.\d+))?$/);
 if(!match)throw Error('Enter shutter time as 1/250, 0.004, or 2 seconds.');
 const seconds=Number(match[1])/(match[2]===undefined?1:Number(match[2]));
 if(!Number.isFinite(seconds)||seconds<=0)throw Error('Shutter time must be greater than zero.');
 return seconds;
}
function cameraFactor(iso,aperture,seconds,raw){
 if(![iso,aperture,seconds,raw].every(n=>Number.isFinite(n)&&n>0)||!Number.isInteger(iso))throw Error('Enter a positive whole ISO, aperture and shutter time, and capture a valid sensor reading.');
 const factor=250*aperture*aperture/(iso*seconds*raw);
 if(!Number.isFinite(factor)||factor<0.01||factor>100)throw Error('Calculated factor is outside 0.01–100. Check the camera settings, lighting and sensor placement.');
 return factor;
}
async function captureReadings(){
 captured=null;pendingCamera=null;
 const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error('Could not read sensors. Nothing saved; try again.');
 const d=await r.json();captured={tsl:d.tsl,veml:d.veml};
}
function calculateCamera(){
  pendingCamera=null;
  if(!loaded)throw Error('Wait for settings to load.');
  const iso=Number($('cameraIso').value),aperture=Number($('cameraAperture').value),seconds=shutterSeconds($('cameraShutter').value);
  const factors={},updated=[],skipped=[];let large=false;
  for(const [sensor,name] of [['tsl','TSL2561'],['veml','VEML7700']]){
   const sample=captured&&captured[sensor];
   if(!sample||sample.status!=='Valid'||!Number.isFinite(sample.raw)||sample.raw<=0){skipped.push(name+' ('+(sample?sample.status:'not captured')+')');continue;}
   // Validate all usable samples before changing either factor.
   const factor=cameraFactor(iso,aperture,seconds,sample.raw),old=Number($(sensor).value);
   if(old>0&&Math.abs(Math.log2(factor/old))>2)large=true;
   factors[sensor]=Number(factor.toPrecision(8));updated.push(name+' factor '+factor.toFixed(4));
  }
  if(!updated.length)throw Error('No valid captured readings. Capture again in suitable light. No calibration saved.');
  for(const sensor of Object.keys(factors))$(sensor).value=factors[sensor];
  // Retain one valid sensor for the existing saved-reference comparison.
  const summary=updated.join('; ')+'. '+(skipped.length?'Unchanged: '+skipped.join(', ')+'. ':'')+
   (large?'Large correction: check placement and repeat the comparison.':'');
  pendingCamera={signature:cameraSignature(),sensor:factors.tsl!==undefined?'tsl':'veml',iso,aperture,seconds,summary};
  $('cameraResult').textContent=summary+' Not saved yet.';
}
let cameraSaving=false;
$('cameraSave').onclick=async()=>{
 if(cameraSaving||!loaded)return;
 cameraSaving=true;$('cameraSave').disabled=true;$('cameraResult').textContent='Reading sensors and saving...';
 for(const id of ['cameraIso','cameraAperture','cameraShutter'])$(id).disabled=true;
 try{await captureReadings();calculateCamera();await saveForm();}
 catch(e){$('cameraResult').textContent=e.message;}
 finally{cameraSaving=false;$('cameraSave').disabled=false;for(const id of ['cameraIso','cameraAperture','cameraShutter'])$(id).disabled=false;}
};
async function refresh(){if(stopped)return;try{
 const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error('Meter unavailable');const d=await r.json();
 for(const [prefix,s] of [['t',d.tsl],['v',d.veml]]){$(prefix+'r').textContent=s.raw===null?s.status:s.raw.toFixed(2);$(prefix+'c').textContent=s.lux===null?'—':s.lux.toFixed(2);}
 $('exposure').textContent='Meter ('+(d.active||'automatic sensor')+'): '+d.exposure;
 $('meterIso').textContent=d.meterIso===undefined?'':'ISO '+d.meterIso;
 $('meterAperture').textContent=d.meterAperture===undefined?'':'f/'+Number(d.meterAperture).toFixed(1);
 $('meterShutter').textContent=d.meterShutter||'';
 $('shutterOffset').textContent=offsetText(d.shutterOffset);
 $('cameraComparison').textContent=comparisonText(d);
 if(!loaded){
  $('tsl').value=d.settings.tsl;$('veml').value=d.settings.veml;$('sleep').value=d.settings.sleep;
  if(d.settings.cameraSensor){$('cameraIso').value=d.settings.cameraIso;$('cameraAperture').value=d.settings.cameraAperture;$('cameraShutter').value=String(d.settings.cameraSeconds);}
  savedCameraSignature=cameraSignature();loaded=true;$('save').disabled=false;$('cameraSave').disabled=cameraSaving;
 }
 }catch(e){$('exposure').textContent='Disconnected — reopen settings on the meter if needed.';$('cameraComparison').textContent='Camera comparison unavailable while disconnected.';for(const id of ['meterIso','meterAperture','meterShutter','shutterOffset'])$(id).textContent='';}}
async function action(path,body){const r=await fetch(path,{method:'POST',body});const message=await r.text();$('message').textContent=message;if(!r.ok)throw Error(message);}
async function saveForm(){
 if(!loaded)throw Error('Wait for settings to load.');
 if((pendingCamera&&pendingCamera.signature!==cameraSignature())||(!pendingCamera&&cameraSignature()!==savedCameraSignature))throw Error('Camera settings changed. Use Save camera calibration to calculate and save them.');
 const body=new URLSearchParams({tsl:$('tsl').value,veml:$('veml').value,sleep:$('sleep').value});
 if(pendingCamera){body.set('cameraSensor',pendingCamera.sensor);body.set('cameraIso',pendingCamera.iso);body.set('cameraAperture',pendingCamera.aperture);body.set('cameraSeconds',pendingCamera.seconds);}
 await action('/api/settings',body);
 if(pendingCamera){savedCameraSignature=pendingCamera.signature;$('cameraResult').textContent='Camera calibration and reference saved. '+pendingCamera.summary+' See the live comparison above; allow one sensor update.';pendingCamera=null;}
 await refresh();
}
$('settings').onsubmit=async e=>{e.preventDefault();try{await saveForm();}catch(e){$('message').textContent=e.message;}};
for(const [id,path] of [['close','/api/close'],['sleepNow','/api/sleep']])$(id).onclick=async()=>{try{await action(path);stopped=true;}catch(e){$('message').textContent=e.message;}};
let touched=0;document.addEventListener('input',()=>{if(Date.now()-touched>5000){touched=Date.now();fetch('/api/touch',{method:'POST'}).catch(()=>{});}});
refresh();setInterval(refresh,1000);
</script></html>
)HTML";
