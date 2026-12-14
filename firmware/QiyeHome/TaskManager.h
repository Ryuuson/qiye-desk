#pragma once
// Served directly by the ESP32. The phone supplies Chinese input through its keyboard.
static const char taskManagerHtml[] PROGMEM = R"QIYE(<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>栖页 · 编辑任务</title>
<style>*{box-sizing:border-box}body{max-width:620px;margin:40px auto;padding:0 22px;background:#f3f1eb;color:#252b31;font:16px/1.7 system-ui,sans-serif}h1{font-size:36px;letter-spacing:-1px}small{color:#60666b}article{border-top:1px solid #c9ccc7;padding:18px 0}button,input{font:inherit}input{width:100%;padding:12px;margin:6px 0 12px;border:1px solid #aaa;border-radius:6px;background:white}button{padding:10px 15px;border:0;border-radius:6px;background:#253947;color:white;cursor:pointer;margin:4px 6px 4px 0}.delete{background:#eee4dc;color:#9a381e}#status{min-height:28px}label{display:block}footer{margin:28px 0;color:#60666b}</style>
<h1>把要做的事，放上桌面。</h1><p>在这里输入中文、调整时长，保存后屏幕会自动更新。<a href="/voice">语音设置</a> · <a href="/network">无线网络</a></p><button id="sync" type="button">同步手机时间</button><p id="status" role="status"></p><section id="list"></section>
<form id="form"><h2 id="heading">新增任务</h2><input type="hidden" id="id" value="0"><label>任务名称<input id="title" required maxlength="31" placeholder="例如：完成电路实验报告"></label><label>预计分钟<input id="minutes" type="number" min="1" max="120" value="25" required></label>
<label>提醒时间（北京时间，留空则不提醒）<input id="reminder" type="datetime-local" step="1"></label>
<button>保存到栖页</button><button type="button" id="cancel">取消编辑</button></form><footer>最多 8 项任务。数据保存在设备里。支持常用简体中文，单项名称限 95 字节。</footer>
<script>
let tasks=[];const $=id=>document.getElementById(id);let busy=false;
function message(s){$('status').textContent=s}
function reset(){$('form').reset();$('id').value='0';$('heading').textContent='新增任务'}
function beijingTime(seconds){
  return seconds ? new Date((seconds+8*3600)*1000).toISOString().slice(0,19) : '';
}
function editTask(task){
  $('id').value=task.id;
  $('title').value=task.title;
  $('minutes').value=task.minutes;
  $('reminder').value=beijingTime(task.reminderAt);
  $('heading').textContent='编辑任务';
  $('title').focus();
}
async function load(){
  const response=await fetch('/api/tasks',{cache:'no-store'});
  if(!response.ok)throw Error('读取失败');
  tasks=(await response.json()).tasks;
  const list=$('list');
  list.replaceChildren();
  for(const task of tasks){
    const article=document.createElement('article');
    const name=document.createElement('strong'), meta=document.createElement('p');
    name.textContent=task.title;
    meta.textContent=task.minutes+' 分钟 · '+(task.done?'已完成':'待完成');
    if(task.reminderAt){
      const time=beijingTime(task.reminderAt).slice(0,16).replace('T',' ');
      meta.textContent+=' · '+time+(task.reminderFired?' 已提醒':' 提醒');
    }
    article.append(name,meta);
    const edit=document.createElement('button'), remove=document.createElement('button');
    edit.type=remove.type='button';
    edit.textContent='编辑';
    remove.textContent='删除';
    remove.className='delete';
    edit.onclick=()=>editTask(task);
    remove.onclick=async()=>{
      if(!confirm('删除这项任务？'))return;
      try{
        await send('/api/tasks/delete',{id:task.id});
        if(Number($('id').value)===task.id)reset();
      }catch(error){message(error.message);}
    };
    article.append(edit,remove);
    list.append(article);
  }
}
async function send(url,data){if(busy)throw Error('正在保存，请稍候');busy=true;try{const r=await fetch(url,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data)});const body=await r.text();if(!r.ok)throw Error(body);await load();message('已保存，屏幕已更新')}finally{busy=false}}
$('form').onsubmit=async e=>{
  e.preventDefault();
  const title=$('title').value.trim();
  if(!title)return message('请输入名称');
  if(new TextEncoder().encode(title).length>95)return message('名称过长，请缩短');
  const id=Number($('id').value), date=$('reminder').value;
  const reminderAt=date ? Date.parse(date+'+08:00')/1000 : 0;
  if(!Number.isSafeInteger(reminderAt) || reminderAt<0)return message('提醒时间无效');
  const previous=tasks.find(task=>task.id===id);
  const data={id,title,minutes:$('minutes').value};
  if(reminderAt!==(previous?.reminderAt||0))data.reminderAt=reminderAt;
  try{
    await send('/api/tasks',data);
    reset();
  }catch(error){message(error.message);}
};
$('cancel').onclick=reset;$('sync').onclick=()=>send('/api/time',{seconds:Math.floor(Date.now()/1000)}).catch(e=>message(e.message));load().catch(()=>message('连接中断，请确认已连接栖页热点后刷新。'));
</script></html>)QIYE";

static const char voiceSetupHtml[] PROGMEM = R"QIYE(<!doctype html><html lang="zh-CN">
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>栖页 · 语音</title><style>body{max-width:580px;margin:36px auto;padding:0 20px;background:#f3f1eb;color:#253947;font:16px/1.65 system-ui,sans-serif}button{font:inherit;margin:0 8px 8px 0;padding:8px 12px;cursor:pointer}#transcript{white-space:pre-wrap;overflow-wrap:anywhere}</style>
<a href="/">返回任务</a><h1>语音识别</h1><p>请在运行语音服务的电脑上打开此页，再启用识别。</p>
<button id="enable">使用这台电脑识别</button><button id="disable">切回本地回放</button>
<p><label>回放音量（%） <input id="volume" type="number" min="0" max="100"></label> <button id="saveVolume">保存音量</button></p>
<button id="testSpeaker">扬声器试音（使用已保存音量）</button>
<p id="status" role="status"></p><h2>最近一次识别</h2><p id="transcript"></p><button id="refresh">刷新文字</button>
<script>
const statusText=document.getElementById('status'), transcript=document.getElementById('transcript');
async function refresh(){const r=await fetch('/api/voice/transcript',{cache:'no-store'});if(!r.ok)throw Error('读取失败');transcript.textContent=(await r.text())||'暂无文字';}
async function setGateway(enabled){
  const r=await fetch('/api/voice/gateway',{method:'POST',body:new URLSearchParams({enabled})});
  const text=await r.text();if(!r.ok)throw Error(text);
  statusText.textContent=enabled==='1'?'识别电脑已设置为 '+text+'，可在助手页按住说话。':text;
}
function report(error){statusText.textContent=error.message}
document.getElementById('testSpeaker').onclick=()=>fetch('/api/voice/test',{method:'POST'}).then(r=>r.text()).then(t=>statusText.textContent=t).catch(report);
const volume=document.getElementById('volume');
fetch('/api/voice/volume',{cache:'no-store'}).then(r=>r.text()).then(v=>volume.value=v).catch(report);
document.getElementById('saveVolume').onclick=async()=>{
  try {
    const r=await fetch('/api/voice/volume',{method:'POST',body:new URLSearchParams({percent:volume.value})});
    statusText.textContent=await r.text();
  } catch(e){report(e);}
};
document.getElementById('enable').onclick=()=>setGateway('1').catch(report);
document.getElementById('disable').onclick=()=>setGateway('0').catch(report);
document.getElementById('refresh').onclick=()=>refresh().catch(report);
refresh().catch(report);
</script></html>)QIYE";

static const char networkSetupHtml[] PROGMEM = R"QIYE(<!doctype html><html lang="zh-CN">
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>栖页 · 无线网络</title><a href="/">返回管理页</a><h1>无线网络</h1>
<p>填写要让栖页连接的 2.4 GHz Wi-Fi。连接成功后会自动校时。</p>
<form id="network"><p><label>网络名称 <input name="ssid" required maxlength="32"></label></p>
<p><label>密码 <input name="password" type="password" maxlength="64" autocomplete="off"></label> 开放网络留空</p>
<button>保存并连接</button> <button type="button" id="forget">忘记网络</button></form>
<p id="status" role="status"></p><button id="refresh">刷新连接状态</button>
<script>
const form=document.getElementById('network'),statusText=document.getElementById('status');
async function request(data){
  try {
    const r=await fetch('/api/network',data?{method:'POST',body:data}:{cache:'no-store'});
    statusText.textContent=await r.text();
    if(r.ok && data){form.reset();setTimeout(()=>request(),4000);}
  } catch {statusText.textContent='请确认仍连着 QIYE-Desk，再刷新状态。';}
}
form.onsubmit=e=>{e.preventDefault();request(new URLSearchParams(new FormData(form)));};
document.getElementById('forget').onclick=()=>request(new URLSearchParams({forget:'1'}));
document.getElementById('refresh').onclick=()=>request();
request();
</script></html>)QIYE";
