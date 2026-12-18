// The device's web pages. Plain HTML, CSS and JS with nothing loaded from the internet, because the
// setup page is used from a phone joined to the device's own hotspot.
#pragma once

static const char PAGE_SETTINGS[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>StreamCube settings</title>
<style>
[hidden]{display:none!important}
:root{--bg:#0f1316;--card:#171d21;--fg:#e8edf0;--muted:#94a2ab;--line:#2a343b;--accent:#38c172;--warn:#f0b429}
@media (prefers-color-scheme:light){:root{--bg:#f2f5f7;--card:#fff;--fg:#162026;--muted:#5c6b74;--line:#d6dee3;--accent:#198754;--warn:#a86b00}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,sans-serif}
main{max-width:560px;margin:0 auto;padding:20px 16px 48px;display:grid;gap:16px}
h1{font-size:1.4rem;margin:0}h2{font-size:1rem;margin:0 0 4px}p{margin:0;color:var(--muted)}
section{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:16px;display:grid;gap:12px}
label{display:grid;gap:4px;font-weight:600;font-size:.9rem}small{font-weight:400;color:var(--muted)}
input,select{font:inherit;color:var(--fg);background:var(--bg);border:1px solid var(--line);border-radius:7px;padding:9px 10px;width:100%}
.row{display:grid;grid-template-columns:1fr 1fr;gap:12px}
button{font:600 1rem system-ui,sans-serif;border:0;border-radius:8px;padding:12px;background:var(--accent);color:#fff;cursor:pointer}
button:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--accent);outline-offset:1px}
#status{font-size:.9rem;color:var(--muted)}#msg,#ytMsg{font-weight:600}#msg.err,#ytMsg.err{color:var(--warn)}
a{color:var(--accent)}
.code{border:2px solid var(--accent);border-radius:10px;padding:12px;display:grid;gap:8px}
.big{font:700 2rem/1.1 ui-monospace,Menlo,monospace;letter-spacing:.12em;user-select:all}
button.small{padding:6px 12px;font-size:.9rem}button.danger{background:#b33}
details{border:1px solid var(--line);border-radius:8px;padding:10px 12px}summary{cursor:pointer}
ol{margin:8px 0;padding-left:20px;display:grid;gap:6px}code{background:var(--bg);padding:1px 4px;border-radius:4px}
</style></head><body><main>
<header><h1>StreamCube</h1><p id="status">Loading…</p></header>
<form id="f">
<section><h2>WiFi</h2>
<label>Network name<input id="ssid" name="ssid" list="nets" autocomplete="off" required><datalist id="nets"></datalist>
<small>2.4 GHz networks only.</small></label>
<label>Password<input id="wifipw" name="wifipw" type="password" autocomplete="new-password"><small id="wifipwHint"></small></label>
</section>
<section id="ytSection"><h2>YouTube</h2>
<p id="ytState">Loading…</p>
<div id="ytCode" hidden class="code">
<p>On this computer or your phone, open <a id="ytLink" href="https://www.google.com/device" target="_blank" rel="noopener"><b>google.com/device</b></a> and enter:</p>
<div class="big" id="ytUserCode"></div>
<p><button type="button" id="ytCopy" class="small">Copy code</button> <small id="ytLeft"></small></p>
<p>Then choose the Google account of your YouTube channel (pick the channel if Google asks), go past <i>"Google hasn't verified this app"</i> (Advanced &gt; Go to StreamCube), and tap <b>Allow</b>. Or scan the QR code on the cube's screen: it's the same sign-in.</p>
</div>
<button type="button" id="signout" hidden class="danger">Sign out of YouTube</button>
<details id="ytHelp"><summary><b>Set up the YouTube app</b> (one time, about 5 minutes)</summary>
<p>StreamCube signs in to YouTube through a small "app" that you create in your own Google account. It's free. Names in Google's console may differ slightly from these.</p>
<ol>
<li>Open <a href="https://console.cloud.google.com/" target="_blank" rel="noopener">Google Cloud Console</a> and sign in with your Google account. If it asks, accept the terms.</li>
<li><b>Create a project:</b> click the project picker at the top &gt; <b>New project</b> &gt; name it <code>StreamCube</code> &gt; <b>Create</b>. Make sure it's selected at the top.</li>
<li><b>Turn on YouTube's API:</b> open <a href="https://console.cloud.google.com/apis/library/youtube.googleapis.com" target="_blank" rel="noopener">YouTube Data API v3</a> and click <b>Enable</b>.</li>
<li><b>Describe the app:</b> open <a href="https://console.cloud.google.com/auth/overview" target="_blank" rel="noopener">Google Auth Platform</a> &gt; <b>Get started</b>. App name <code>StreamCube</code>, support email: yours. Audience: <b>External</b>. Contact email: yours. Agree, then <b>Create</b>.</li>
<li><b>Add yourself as a test user:</b> open <a href="https://console.cloud.google.com/auth/audience" target="_blank" rel="noopener">Audience</a> &gt; <b>Test users</b> &gt; <b>Add users</b>, and add the Google account that owns your YouTube channel. While the app is in "Testing", Google refuses anyone not on this list, and ends the cube's sign-in every 7 days (the cube then shows a new code to scan).
<br><b>To stop the weekly sign-in, publish the app</b> (Audience &gt; <b>Publish app</b>, status <b>In production</b>). Google allows that only once <a href="https://console.cloud.google.com/auth/branding" target="_blank" rel="noopener">Branding</a> has a <b>home page</b> and a <b>privacy policy</b> link, on a domain listed under Authorized domains. Leave the logo empty: a logo needs Google's verification. You don't need to submit the app for verification.</li>
<li><b>Create the client:</b> open <a href="https://console.cloud.google.com/auth/clients" target="_blank" rel="noopener">Clients</a> &gt; <b>Create client</b>. Application type: <b>TVs and Limited Input devices</b>. Name: <code>StreamCube</code>. <b>Create</b>.</li>
<li>Copy the <b>Client ID</b> and <b>Client secret</b> into the boxes below and click <b>Save YouTube app</b>. Copy the secret straight away: Google may not show it again (you can always add a new secret to the client).</li>
<li>A sign-in code appears above and on the cube. Follow it to sign in.</li>
</ol>
<p>StreamCube asks only for read-only access to YouTube. It reads which stream is live, its health and its viewer counts, and can't change anything on your channel.</p>
</details>
<label>Client ID<input id="ytcid" autocomplete="off" spellcheck="false" placeholder="1234-abc.apps.googleusercontent.com"></label>
<label>Client secret<input id="ytcsec" type="password" autocomplete="new-password" spellcheck="false"><small id="ytcsecHint"></small></label>
<button type="button" id="ytSave">Save YouTube app</button>
<p id="ytMsg" role="status"></p>
</section>
<section><h2>Display</h2>
<label>Clock<select id="h24" name="h24"><option value="0">12-hour</option><option value="1">24-hour</option></select></label>
<label>Time zone<select id="tz" name="tz">
<option value="EST5EDT,M3.2.0,M11.1.0">US Eastern</option><option value="CST6CDT,M3.2.0,M11.1.0">US Central</option>
<option value="MST7MDT,M3.2.0,M11.1.0">US Mountain</option><option value="MST7">US Arizona</option>
<option value="PST8PDT,M3.2.0,M11.1.0">US Pacific</option><option value="AKST9AKDT,M3.2.0,M11.1.0">US Alaska</option>
<option value="HST10">US Hawaii</option><option value="GMT0BST,M3.5.0/1,M10.5.0">UK, Ireland</option>
<option value="CET-1CEST,M3.5.0,M10.5.0/3">Central Europe</option><option value="AEST-10AEDT,M10.1.0,M4.1.0/3">Australia Eastern</option>
<option value="UTC0">UTC</option></select></label>
<label>Viewer graph<select id="grm" name="grm"><option value="0">Whole stream</option><option value="10">Last 10 minutes</option>
<option value="15">Last 15 minutes</option><option value="30">Last 30 minutes</option><option value="60">Last hour</option>
<option value="120">Last 2 hours</option></select></label>
<label>Daytime brightness <small id="brightOut"></small><input id="bright" name="bright" type="range" min="5" max="100" step="5"></label>
</section>
<section><h2>Night dimming</h2>
<label style="display:flex;gap:8px;align-items:center;font-weight:400"><input type="checkbox" id="ndim" name="ndim" value="1" style="width:auto">Dim the screen at night</label>
<div class="row"><label>Night starts<input id="nstart" name="nstart" type="time" value="22:00"></label>
<label>Night ends<input id="nend" name="nend" type="time" value="06:00"></label></div>
<label>Night brightness <small id="nbrightOut"></small><input id="nbright" name="nbright" type="range" min="0" max="100" step="5"></label>
<p>0% turns the screen off at night. Uses the time zone above; the daytime brightness applies the rest of the day. Brightness changes apply and are saved right away.</p>
</section>
<section><h2>Settings password</h2>
<p>Optional. When set, this page and firmware updates ask for user <b>admin</b> and this password.</p>
<label>New password<input id="adminpw" name="adminpw" type="password" autocomplete="new-password"><small id="adminHint"></small></label>
<label style="display:flex;gap:8px;align-items:center;font-weight:400"><input type="checkbox" name="adminclear" value="1" style="width:auto">Remove the settings password</label>
</section>
<button type="submit">Save and restart</button><p id="msg" role="status"></p>
</form>
<p><a href="/update">Update firmware</a></p>
</main><script>
const $=id=>document.getElementById(id)
const keepHint="Saved. Leave empty to keep it."
async function load(){
  try{
    const s=await (await fetch("/api/settings")).json()
    for(const k of ["ssid","h24","tz","grm","bright","nstart","nend","nbright"]) if(k in s) $(k).value=s[k]
    $("ndim").checked=!!s.ndim
    $("nbrightOut").textContent=$("nbright").value+"%"
    $("wifipwHint").textContent=s.hasWifiPassword?keepHint:""
    $("ytcid").value=s.ytcid||""
    $("ytcsecHint").textContent=s.hasClientSecret?keepHint:""
    $("signout").hidden=!s.signedIn
    $("ytHelp").open=!s.haveClient
    $("adminHint").textContent=s.hasAdminPassword?"A password is set. Leave empty to keep it.":"No password set."
    $("brightOut").textContent=$("bright").value+"%"
    const st=await (await fetch("/api/status")).json()
    $("status").textContent=`${st.board} · v${st.version} · ${st.wifi} · YouTube: ${st.youtube}`
  }catch(e){$("status").textContent="Could not load settings."}
  try{
    const nets=await (await fetch("/api/scan")).json()
    $("nets").replaceChildren(...nets.map(n=>{const o=document.createElement("option");o.value=n;return o}))
  }catch(e){}
}
// Brightness acts at once: the screen follows the slider while dragging, and the brightness
// settings are stored when a control is released, without a restart.
let busy=false,next=null
function send(q){if(busy){next=q;return}busy=true
  fetch("/api/brightness?"+q).catch(()=>{}).finally(()=>{busy=false;if(next){const n=next;next=null;send(n)}})}
function storeBrightness(){
  send(new URLSearchParams({bright:$("bright").value,ndim:$("ndim").checked?1:0,nstart:$("nstart").value,
    nend:$("nend").value,nbright:$("nbright").value,save:1}).toString())
  $("msg").className="";$("msg").textContent="Brightness saved."}
for(const [id,out] of [["bright","brightOut"],["nbright","nbrightOut"]]){
  $(id).addEventListener("input",()=>{$(out).textContent=$(id).value+"%";send("preview="+$(id).value)})
  $(id).addEventListener("change",storeBrightness)}
for(const id of ["ndim","nstart","nend"]) $(id).addEventListener("change",storeBrightness)
$("f").addEventListener("submit",async e=>{
  e.preventDefault()
  $("msg").className="";$("msg").textContent="Saving…"
  const r=await fetch("/api/save",{method:"POST",body:new URLSearchParams(new FormData($("f")))})
  $("msg").className=r.ok?"":"err"
  $("msg").textContent=r.ok?"Saved. StreamCube is restarting; this page stops responding while it joins your WiFi.":"Could not save: "+await r.text()
})
// The sign-in, shown here as well as on the cube: refreshed every few seconds until it's done.
let ytTimer=null
async function ytPoll(){
  clearTimeout(ytTimer)
  let si={}
  try{const st=await (await fetch("/api/status")).json();si=st.signIn||{};var ch=st.channel,pv=st.stream=="preview",live=st.stream=="live"||pv?st.streamTitle:""}catch(e){ytTimer=setTimeout(ytPoll,5000);return}
  const msgs={signedIn:"Signed in"+(ch?" as "+ch:"")+". "+(live?"Showing: "+live+(pv?" (preview)":""):"The cube shows your stream whenever you're live."),
    needClient:"Not set up yet: follow the steps below to create the YouTube app, then paste its client ID and secret.",
    badClient:"Google refused this client ID or secret. Check both below (the client type must be \"TVs and Limited Input devices\").",
    code:"Sign in to finish:",starting:"Getting a sign-in code from Google…"}
  $("ytState").textContent=msgs[si.state]||"…"
  $("ytCode").hidden=si.state!="code"
  $("signout").hidden=si.state!="signedIn"
  if(si.state=="code"){
    $("ytUserCode").textContent=si.code
    if(si.url)$("ytLink").href=si.url
    $("ytLeft").textContent="Code valid for "+Math.ceil(si.secondsLeft/60)+" more minutes."
  }
  ytTimer=setTimeout(ytPoll,si.state=="signedIn"?20000:3000)
}
$("ytCopy").addEventListener("click",()=>{
  const t=$("ytUserCode").textContent
  // The clipboard API needs https; on the cube's plain-http page, select the text instead.
  if(navigator.clipboard&&window.isSecureContext)navigator.clipboard.writeText(t).then(()=>{$("ytCopy").textContent="Copied"})
  else{const r=document.createRange();r.selectNodeContents($("ytUserCode"));const sel=getSelection();sel.removeAllRanges();sel.addRange(r);$("ytCopy").textContent="Selected: press Ctrl/Cmd+C"}
})
$("ytSave").addEventListener("click",async()=>{
  const m=$("ytMsg");m.className="";m.textContent="Saving…"
  const r=await fetch("/api/youtube",{method:"POST",body:new URLSearchParams({cid:$("ytcid").value,csec:$("ytcsec").value})})
  m.className=r.ok?"":"err";m.textContent=r.ok?"Saved. Getting a sign-in code…":"Could not save: "+await r.text()
  if(r.ok){$("ytcsec").value="";$("ytcsecHint").textContent=keepHint;$("ytHelp").open=false;setTimeout(ytPoll,1500)}
})
$("signout").addEventListener("click",async()=>{
  if(!confirm("Sign StreamCube out of YouTube? It will show a new sign-in code."))return
  const r=await fetch("/api/signout",{method:"POST"})
  $("msg").className=r.ok?"":"err";$("msg").textContent=r.ok?"Signed out. A new sign-in code is on its way.":"Could not sign out."
  load();setTimeout(ytPoll,1500)})
load()
ytPoll()
</script></body></html>)HTML";

// The update page is sent in two parts with the device's details between them: const B={board,version,feed}.
static const char PAGE_UPDATE_A[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>StreamCube update</title>
<style>*{box-sizing:border-box}body{margin:0;background:#0f1316;color:#e8edf0;font:15px/1.45 system-ui,sans-serif}
main{max-width:560px;margin:0 auto;padding:20px 16px;display:grid;grid-template-columns:minmax(0,1fr);gap:14px}
input,button{font:inherit}button{font-weight:600;border:0;border-radius:8px;padding:12px;background:#38c172;color:#fff}
p{color:#94a2ab;margin:0}b{color:#e8edf0}a{color:#38c172}code{color:#e8edf0;font-size:14px;word-break:break-all}
.box{border:1px solid #26323a;border-radius:10px;padding:12px 14px;display:grid;gap:8px}
button:disabled{opacity:.5}#msg.bad{color:#ff8a65}</style></head><body><main>
<h1>Update firmware</h1><script>const B=)HTML";

static const char PAGE_UPDATE_B[] PROGMEM = R"HTML(</script>
<p id="dev"></p>
<div class="box">
<p id="latest">Checking for the latest version…</p>
<button id="auto" type="button" hidden></button>
<p><a href="https://github.com/vortecguy/streamcube/releases/latest" target="_blank" rel="noopener">StreamCube releases on GitHub</a></p>
</div>
<div class="box">
<p><b>Or install a file yourself:</b> <code>streamcube-&lt;version&gt;.bin.gz</code> (the plain <code>.bin</code> works too).</p>
<form id="f"><input id="file" type="file" accept=".bin,.gz" required> <button>Upload</button></form>
</div>
<p id="msg" role="status"></p>
<p>Keep the cube powered until it restarts. Settings and the YouTube sign-in are kept.</p>
<p><a href="/">Back to settings</a></p>
</main><script>
const $=id=>document.getElementById(id)
$("dev").innerHTML="This device: <b></b> running StreamCube <b></b>"
$("dev").children[0].textContent=B.board;$("dev").children[1].textContent="v"+B.version
// Versions such as 0.1.7-dev compare as [0,1,7,n]; a release comes after its test builds.
function ver(v){const m=/^(\d+)\.(\d+)\.(\d+)(?:-\D*(\d*))?/.exec(v)||[];return [+m[1]||0,+m[2]||0,+m[3]||0,m[4]===undefined?1e9:+m[4]||0]}
function cmp(a,b){a=ver(a);b=ver(b);for(let i=0;i<4;i++)if(a[i]!=b[i])return a[i]-b[i];return 0}
// The newest release, published on the project site with the update file beside it (a web page can't
// fetch GitHub's release downloads; GitHub Pages allows it). The query keeps caches out.
let NEW=null
fetch(B.feed+"latest.json?t="+Date.now(),{cache:"no-store"}).then(r=>r.json()).then(j=>{
  const tag=String(j.version||""),f=j.esp8266,l=$("latest")
  if(!tag||!f||!f.file)throw 0
  const d=cmp(tag,B.version)
  if(d==0){l.textContent="This cube has the latest version, v"+tag+"."}
  else if(d<0){l.textContent="This cube runs v"+B.version+", newer than the latest release (v"+tag+"). No update needed."}
  else{
    NEW={tag,...f}
    l.textContent="A newer version is out: v"+tag+". "
    const k=document.createElement("a");k.href="https://github.com/vortecguy/streamcube/releases/tag/v"+tag;k.target="_blank";k.rel="noopener";k.textContent="What's new";l.append(k)
    $("auto").textContent="Download and install v"+tag;$("auto").hidden=false}
}).catch(()=>{$("latest").textContent="Couldn't check for a newer version: this browser may have no internet connection. Download the file from GitHub instead."})
// What a file is, from its first bytes: gzip; a complete ESP32 image (starts with blank flash); an app
// image (0xE9), which is an ESP32 one when the app descriptor's magic sits at byte 32.
function problem(b){
  if(b[0]==0x1f&&b[1]==0x8b)return""
  if(b[0]==0xff||b[0]==0xe9&&b[32]==0x32&&b[33]==0x54&&b[34]==0xcd&&b[35]==0xab)return"This file is for an ESP32 board, not this cube. Use streamcube-<version>.bin.gz."
  if(b[0]==0xe9)return""
  return"This isn't a firmware file. Use streamcube-<version>.bin.gz."}
// SHA-256 of the download, checked against the published one: the page is served over plain http,
// where the browser's own crypto is not available.
function sha256(d){
  const K=[],H=[1779033703,3144134277,1013904242,2773480762,1359893119,2600822924,528734635,1541459225]
  for(let n=2,c=0;c<64;n++){let p=1;for(let i=2;i*i<=n;i++)if(n%i==0){p=0;break}if(p)K[c++]=(Math.cbrt(n)%1)*4294967296|0}
  const l=d.length,nb=((l+9+63)>>6)<<6,m=new Uint8Array(nb);m.set(d);m[l]=128
  const v=new DataView(m.buffer);v.setUint32(nb-8,Math.floor(l/536870912));v.setUint32(nb-4,l*8>>>0)
  const w=new Int32Array(64),R=(x,n)=>x>>>n|x<<32-n
  for(let o=0;o<nb;o+=64){
    for(let i=0;i<16;i++)w[i]=v.getInt32(o+i*4)
    for(let i=16;i<64;i++){const a=w[i-15],b=w[i-2];w[i]=(R(a,7)^R(a,18)^a>>>3)+w[i-16]+(R(b,17)^R(b,19)^b>>>10)+w[i-7]|0}
    let [a,b,c,e,f,g,h,k]=H,t
    for(let i=0;i<64;i++){t=k+(R(f,6)^R(f,11)^R(f,25))+(f&g^~f&h)+K[i]+w[i]|0
      const u=(R(a,2)^R(a,13)^R(a,22))+(a&b^a&c^b&c)|0;k=h;h=g;g=f;f=e+t|0;e=c;c=b;b=a;a=t+u|0}
    ;[a,b,c,e,f,g,h,k].forEach((x,i)=>H[i]=H[i]+x|0)}
  return H.map(x=>(x>>>0).toString(16).padStart(8,"0")).join("")}
function say(t,bad){const m=$("msg");m.className=bad?"bad":"";m.textContent=t}
function busy(on){$("auto").disabled=on;$("f").querySelector("button").disabled=on}
async function upload(blob){
  const p=problem(new Uint8Array(await blob.slice(0,64).arrayBuffer()))
  if(p){say(p,1);busy(false);return}
  const fd=new FormData();fd.append("firmware",blob,blob.name||"firmware.bin")
  const x=new XMLHttpRequest();x.open("POST","/update")
  x.upload.onprogress=p=>say("Installing: sending to the cube "+Math.round(p.loaded*100/p.total)+"%")
  x.onload=()=>{if(x.status==200){say("Done. The cube is restarting; this page reloads in 30 seconds.");setTimeout(()=>location.reload(),30000)}else{say("Update failed: "+x.responseText,1);busy(false)}}
  x.onerror=()=>{say("Upload interrupted.",1);busy(false)};x.send(fd)}
$("f").addEventListener("submit",e=>{e.preventDefault();busy(true);say("");upload($("file").files[0])})
$("auto").addEventListener("click",async()=>{
  if(!NEW)return;busy(true)
  try{
    const r=await fetch(B.feed+NEW.file,{cache:"no-store"});if(!r.ok)throw"the download failed ("+r.status+")"
    const rd=r.body.getReader(),parts=[];let got=0
    for(;;){const {done,value}=await rd.read();if(done)break;parts.push(value);got+=value.length
      say("Downloading v"+NEW.tag+": "+Math.round(got*100/NEW.size)+"%")}
    const d=new Uint8Array(got);let o=0;for(const p of parts){d.set(p,o);o+=p.length}
    if(got!=NEW.size)throw"the download was incomplete"
    say("Checking the download…");await new Promise(r=>setTimeout(r,20))
    if(sha256(d)!=NEW.sha256)throw"the download didn't match its checksum"
    const blob=new Blob([d]);blob.name=NEW.file;upload(blob)
  }catch(e){say("Couldn't download the update: "+(typeof e=="string"?e:"no internet connection?")+". Nothing was changed; try again, or download the file yourself.",1);busy(false)}})
</script></body></html>)HTML";
