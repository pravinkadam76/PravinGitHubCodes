// Run with Node and the two HTML dumps from lan_dashboard_test.cpp.
const assert=require('node:assert/strict'),fs=require('node:fs'),vm=require('node:vm');
const read=n=>fs.readFileSync(process.argv[n],'utf8');
const html=read(2),muted=read(3);
assert.match(html,/id="mic-panel" data-mic="on"/);
assert.match(html,/value="1">Mute mic/);
assert.match(muted,/value="0">Unmute mic/);
assert.equal(muted.match(/class="secondary needs-mic" disabled/g).length,2);
const elements={};
for(const m of html.matchAll(/<[^>]*?\bid="([^"]+)"[^>]*>/g)){
  elements[m[1]]={dataset:{},disabled:false,value:m[0].match(/value="([^"]*)"/)?.[1]};
}
const wakeControls=[{},{}],calls=[];
const doc={getElementById:id=>elements[id],querySelectorAll:()=>wakeControls,addEventListener(){}};
const btn=elements['mic-button'],panel=elements['mic-panel'],label=elements['mic-label'];
let reply='on',fail=false;
const env={document:doc,setTimeout:()=>1,clearTimeout(){},AbortController,URLSearchParams,
  fetch:async (path,opt)=>{
    if(fail)throw Error('offline');
    if(path==='/microphone'){
      assert.equal(opt.method,'POST');
      assert.equal(opt.body.get('csrf'),elements.csrf.value);
      calls.push(opt.body.get('muted'));
    }else assert.equal(path,'/status');
    return {ok:reply!=='temporary',headers:{get:()=>reply},text:async()=>'Wake phrase: Paused'};
  }};
vm.runInNewContext(html.match(/<script nonce="[^"]+">([\s\S]*?)<\/script>/)[1],env);
(async()=>{
  reply='muted';let pending=env.refresh(true);
  assert.equal(btn.disabled,true);assert.equal(label.textContent,'Pending');
  await pending;assert.equal(label.textContent,'Mic muted');
  assert.equal(btn.textContent,'Unmute mic');assert(wakeControls.every(b=>b.disabled));
  reply='on';await env.refresh(true);
  assert.deepEqual(calls,['1','0']);assert.equal(label.textContent,'Mic enabled');
  assert(wakeControls.every(b=>!b.disabled));
  reply='muted';await env.refresh(false);assert.equal(panel.dataset.mic,'muted');
  fail=true;await env.refresh(true);
  assert.equal(label.textContent,'Status unknown');assert.equal(btn.value,'1');
  fail=false;reply='temporary';await env.refresh(true);
  assert.match(elements['mic-help'].textContent,/Temporary mute/);
  assert.equal(btn.disabled,false);
  console.log('Dashboard script passed with simulated DOM and HTTP replies.');
})().catch(e=>{console.error(e);process.exitCode=1});
