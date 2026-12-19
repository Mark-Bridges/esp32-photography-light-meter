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
</style>
<h1>Light meter</h1><p>Calibration &amp; power</p>
<section><h2>Live readings</h2>
<table><tr><th>Sensor</th><th>Uncalibrated lux</th><th>Calibrated lux</th></tr>
<tr><td>TSL2561</td><td id="tr">—</td><td id="tc">—</td></tr>
<tr><td>VEML7700</td><td id="vr">—</td><td id="vc">—</td></tr></table>
<p id="exposure">Waiting for meter…</p><p id="cameraComparison">No saved camera reference.</p><small>The meter readout uses its own ISO/aperture and automatically selected sensor. The camera comparison uses the saved reference sensor and camera settings. Readings refresh every second.</small></section>
<section><h2>Calibrate against a camera</h2>
<p>No lux reference needed. Use steady, continuous light and a matte photographic grey card. Meter the card with the camera (spot metering, or fill the metered area). Turn Auto ISO off, set exposure compensation to zero, and note the ISO, aperture and shutter time for a centred meter indication. Do not use flash.</p>
<p>With the final diffuser fitted, place this meter at the card, facing the camera, without shading it. Keep the lighting unchanged while capturing the reading. Pointing both devices towards an arbitrary scene does not make their readings equivalent.</p>
<button type="button" id="capture">1. Capture meter readings</button>
<p id="captured" role="status">No reading captured yet.</p>
<label for="cameraSensor">Sensor to calibrate</label><select id="cameraSensor"><option value="tsl">TSL2561</option><option value="veml">VEML7700</option></select>
<label for="cameraIso">Camera ISO (actual value)</label><input id="cameraIso" type="number" min="1" step="1" value="400">
<label for="cameraAperture">Camera aperture (f-number)</label><input id="cameraAperture" type="number" min="0.1" step="any" value="2.8">
<label for="cameraShutter">Camera shutter time (seconds or fraction)</label><input id="cameraShutter" type="text" placeholder="1/250, 0.004, or 2" autocomplete="off">
<button type="button" id="cameraCalculate" disabled>2. Calculate selected sensor factor</button>
<button type="button" id="cameraSave" disabled>Save camera calibration</button>
<p id="cameraResult" role="status"></p>
<small>Save camera calibration calculates and saves the selected sensor factor and camera reference together. Calculate previews the factor without saving. Capture again whenever the light changes. Calibrate the other sensor separately; this matches the camera's exposure judgement, not certified lux accuracy.</small>
</section>
<form id="settings"><section><h2>Calibration factors / lux reference</h2>
<p>Use the camera method above, or enter a factor from a trusted lux reference: factor = reference lux ÷ uncalibrated lux. Larger factors give shorter exposures. Check both sensors at several light levels.</p>
<label for="tsl">TSL2561 factor</label><input id="tsl" name="tsl" type="number" min="0.01" max="100" step="any" required>
<label for="veml">VEML7700 factor</label><input id="veml" name="veml" type="number" min="0.01" max="100" step="any" required>
<small>1.0 means no correction. Allowed range: 0.01–100. Values apply after saving.</small>
</section><section><h2>Power</h2>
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
function cameraSignature(){return ['cameraSensor','cameraIso','cameraAperture','cameraShutter'].map(id=>$(id).value).join('|');}
function timeText(seconds){return seconds<1?'1/'+(1/seconds).toFixed(1)+' s':Number(seconds.toPrecision(4))+' s';}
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
$('capture').onclick=async()=>{
 captured=null;pendingCamera=null;$('cameraCalculate').disabled=true;$('cameraSave').disabled=true;$('cameraResult').textContent='';
 try{
  const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error('Could not capture readings.');
  const d=await r.json();captured={tsl:d.tsl,veml:d.veml};
  const describe=s=>s.status==='Valid'&&Number.isFinite(s.raw)&&s.raw>0?s.raw.toFixed(2)+' uncalibrated lux':s.status;
  $('captured').textContent='Captured: TSL2561 '+describe(d.tsl)+'; VEML7700 '+describe(d.veml)+'. Readings are held while you enter the camera settings.';
  $('cameraCalculate').disabled=false;
  $('cameraSave').disabled=!loaded;
  fetch('/api/touch',{method:'POST'}).catch(()=>{});
 }catch(e){$('captured').textContent=e.message;}
};
function calculateCamera(){
  pendingCamera=null;
  if(!loaded)throw Error('Wait for settings to load.');
  const sensor=$('cameraSensor').value,sample=captured&&captured[sensor];
  if(!sample||sample.status!=='Valid'||!Number.isFinite(sample.raw)||sample.raw<=0)throw Error('The selected sensor has no valid captured reading. Capture again in suitable light.');
  const factor=cameraFactor(Number($('cameraIso').value),Number($('cameraAperture').value),shutterSeconds($('cameraShutter').value),sample.raw);
  const old=Number($(sensor).value),stops=old>0&&Number.isFinite(old)?Math.log2(factor/old):null;
  $(sensor).value=Number(factor.toPrecision(8));
  pendingCamera={signature:cameraSignature(),sensor,iso:Number($('cameraIso').value),aperture:Number($('cameraAperture').value),seconds:shutterSeconds($('cameraShutter').value)};
  $('cameraResult').textContent=(sensor==='tsl'?'TSL2561':'VEML7700')+' factor: '+factor.toFixed(4)+'. '+
   (stops===null?'':Math.abs(stops).toFixed(2)+' stops '+(stops>=0?'shorter':'longer')+' exposure than the factor currently entered. ')+
   'Not saved yet — select Save settings below.'+(stops!==null&&Math.abs(stops)>2?' Large correction: recheck placement, camera settings and repeat the comparison before saving.':'');
}
$('cameraCalculate').onclick=()=>{try{calculateCamera();}catch(e){$('cameraResult').textContent=e.message;}};
$('cameraSave').onclick=async()=>{try{calculateCamera();await saveForm();}catch(e){$('cameraResult').textContent=e.message;}};
async function refresh(){if(stopped)return;try{
 const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error('Meter unavailable');const d=await r.json();
 for(const [prefix,s] of [['t',d.tsl],['v',d.veml]]){$(prefix+'r').textContent=s.raw===null?s.status:s.raw.toFixed(2);$(prefix+'c').textContent=s.lux===null?'—':s.lux.toFixed(2);}
 $('exposure').textContent='Meter ('+(d.active||'automatic sensor')+'): '+d.exposure;
 $('cameraComparison').textContent=comparisonText(d);
 if(!loaded){
  $('tsl').value=d.settings.tsl;$('veml').value=d.settings.veml;$('sleep').value=d.settings.sleep;
  if(d.settings.cameraSensor){$('cameraSensor').value=d.settings.cameraSensor===1?'tsl':'veml';$('cameraIso').value=d.settings.cameraIso;$('cameraAperture').value=d.settings.cameraAperture;$('cameraShutter').value=String(d.settings.cameraSeconds);}
  savedCameraSignature=cameraSignature();loaded=true;$('save').disabled=false;$('cameraSave').disabled=!captured;
 }
 }catch(e){$('exposure').textContent='Disconnected — reopen settings on the meter if needed.';$('cameraComparison').textContent='Camera comparison unavailable while disconnected.';}}
async function action(path,body){const r=await fetch(path,{method:'POST',body});const message=await r.text();$('message').textContent=message;if(!r.ok)throw Error(message);}
async function saveForm(){
 if(!loaded)throw Error('Wait for settings to load.');
 if((pendingCamera&&pendingCamera.signature!==cameraSignature())||(!pendingCamera&&cameraSignature()!==savedCameraSignature))throw Error('Camera settings changed. Use Save camera calibration to calculate and save them.');
 const body=new URLSearchParams({tsl:$('tsl').value,veml:$('veml').value,sleep:$('sleep').value});
 if(pendingCamera){body.set('cameraSensor',pendingCamera.sensor);body.set('cameraIso',pendingCamera.iso);body.set('cameraAperture',pendingCamera.aperture);body.set('cameraSeconds',pendingCamera.seconds);}
 await action('/api/settings',body);
 if(pendingCamera){savedCameraSignature=pendingCamera.signature;pendingCamera=null;$('cameraResult').textContent='Camera calibration and reference saved. See the live comparison above; allow one sensor update.';}
 await refresh();
}
$('settings').onsubmit=async e=>{e.preventDefault();try{await saveForm();}catch(e){$('message').textContent=e.message;}};
for(const [id,path] of [['close','/api/close'],['sleepNow','/api/sleep']])$(id).onclick=async()=>{try{await action(path);stopped=true;}catch(e){$('message').textContent=e.message;}};
let touched=0;document.addEventListener('input',()=>{if(Date.now()-touched>5000){touched=Date.now();fetch('/api/touch',{method:'POST'}).catch(()=>{});}});
refresh();setInterval(refresh,1000);
</script></html>
)HTML";
