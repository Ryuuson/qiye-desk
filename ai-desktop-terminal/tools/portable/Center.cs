using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using System.Collections.Generic;
using System.Threading;

partial class Center : Form {
    static readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    static readonly string home = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"Qiye");
    static readonly string secret = Path.Combine(home,"portable-key.dpapi");
    static readonly string profile = Path.Combine(home,"voice_config.json");
    static readonly JavaScriptSerializer json = new JavaScriptSerializer();
    static readonly Color ink = Color.FromArgb(38,48,43), green = Color.FromArgb(40,90,68), orange = Color.FromArgb(175,73,30);

    ComboBox nets = new ComboBox();
    TextBox key = new TextBox();
    CheckBox remember = new CheckBox();
    Button run, usb, refresh, voiceButton, guideBtn;
    Label endpoint, status, voiceLabel, credential, usbStatus;
    Process server, companion, demoTool;
    string activeKey="", voice="", model="cosyvoice-v3.5-plus", host="";
    int tries;
    bool healthy;
    readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();
    static string Env(string n) {return (Environment.GetEnvironmentVariable(n)??"").Trim();}
    static string UserKey(){
        string k=Env("DASHSCOPE_API_KEY");
        if(k=="") k=(Environment.GetEnvironmentVariable("DASHSCOPE_API_KEY",EnvironmentVariableTarget.User)??"").Trim();
        return k;
    }
    static byte[] Protect(string k){return ProtectedData.Protect(Encoding.UTF8.GetBytes(k),null,DataProtectionScope.CurrentUser);}
    static string Unprotect(byte[] b){return Encoding.UTF8.GetString(ProtectedData.Unprotect(b,null,DataProtectionScope.CurrentUser));}
    static bool Live(Process p){return p!=null && !p.HasExited;}
    static string Python {get{return Path.Combine(root,@"runtime\python.exe");}}
    static ProcessStartInfo PythonInfo(string args){
        var info=new ProcessStartInfo(Python,"-B -X utf8 "+args);
        info.WorkingDirectory=root;
        info.UseShellExecute=false;
        info.CreateNoWindow=true;
        info.EnvironmentVariables["TCL_LIBRARY"]=Path.Combine(root,@"runtime\tcl\tcl8.6");
        info.EnvironmentVariables["TK_LIBRARY"]=Path.Combine(root,@"runtime\tcl\tk8.6");
        info.EnvironmentVariables.Remove("QIYE_AGENT_DIR");
        return info;
    }
    static List<string> Addresses(){
        var all=new List<KeyValuePair<int,string>>();
        foreach(var n in NetworkInterface.GetAllNetworkInterfaces()){
            if(n.OperationalStatus!=OperationalStatus.Up)continue;
            var props=n.GetIPProperties();
            int rank=n.NetworkInterfaceType==NetworkInterfaceType.Wireless80211?0:1;
            if(!props.GatewayAddresses.Any(a=>a.Address.AddressFamily==AddressFamily.InterNetwork))rank+=4;
            if((n.Name+" "+n.Description).ToLowerInvariant().Contains("virtual") || n.Name.StartsWith("vEthernet"))rank+=8;
            foreach(var u in props.UnicastAddresses){
                if(u.Address.AddressFamily!=AddressFamily.InterNetwork)continue;
                var a=u.Address.GetAddressBytes();
                if(a[0]==10 || (a[0]==192&&a[1]==168) || (a[0]==172&&a[1]>=16&&a[1]<=31))
                    all.Add(new KeyValuePair<int,string>(rank,u.Address+"    "+n.Name));
            }
        }
        return all.OrderBy(e=>e.Key).Select(e=>e.Value).ToList();
    }
    static Dictionary<string,string> Voice(string file){
        var v=json.Deserialize<Dictionary<string,string>>(File.ReadAllText(file,Encoding.UTF8));
        string id,m;
        if(v==null || !v.TryGetValue("voice_id",out id) || String.IsNullOrWhiteSpace(id) || id.Length>256)
            throw new FormatException();
        if(!v.TryGetValue("model",out m) || String.IsNullOrWhiteSpace(m))m="cosyvoice-v3.5-plus";
        return new Dictionary<string,string>{{"voice_id",id.Trim()},{"model",m.Trim()}};
    }
    void LoadVoice(){
        voice=Env("QIYE_VOICE_ID");
        model=Env("QIYE_TTS_MODEL");
        try{
            if(File.Exists(profile)){
                var v=Voice(profile);
                if(voice=="")voice=v["voice_id"];
                if(model=="")model=v["model"];
            }
        }catch{}
        if(model=="")model="cosyvoice-v3.5-plus";
        voiceLabel.Text=voice==""?"未配置音色 · 可先使用文字问答":"奶蛙音色已配置  /  "+model;
        voiceLabel.ForeColor=voice==""?orange:green;
    }
    void ImportVoice(){
        using(var dialog=new OpenFileDialog{Filter="音色配置 (*.json)|*.json",Title="选择原电脑上的 voice_config.json"}){
            if(dialog.ShowDialog()!=DialogResult.OK)return;
            try {
                var v=Voice(dialog.FileName);
                if(File.Exists(profile) && MessageBox.Show("更新这台电脑的栖页音色配置？两款设备都会使用新音色。","栖页",MessageBoxButtons.YesNo)!=DialogResult.Yes)return;
                File.WriteAllText(profile,json.Serialize(v),new UTF8Encoding(false));
                LoadVoice();
            } catch {MessageBox.Show("无法导入，请选择包含 voice_id 和 model 的原始音色配置。");}
        }
    }
    void Scan(){
        nets.Items.Clear();
        foreach(var item in Addresses())nets.Items.Add(item);
        if(nets.Items.Count>0)nets.SelectedIndex=0;
        else {endpoint.Text="未找到局域网 IPv4";status.Text="连接设备所在的 Wi-Fi 或热点，再点刷新。";}
    }
    string Selected(){return nets.SelectedIndex<0?"":nets.SelectedItem.ToString().Split(' ')[0];}
    void State(string msg,bool warn){
        status.Text=msg;status.ForeColor=warn?orange:green;
    }
    bool Prepare(){
        string value=key.Text.Trim();
        if(value!=""){
            try{
                if(remember.Checked) File.WriteAllBytes(secret,Protect(value));
                else if(File.Exists(secret))File.Delete(secret);
            } catch {State("保存失败，请取消勾选后重试。",true);return false;}
            activeKey=value;key.Clear();
            credential.Text=remember.Checked?"密钥已加密保存在当前账户":"仅本次有效";
        }
        if(activeKey==""){Page("settings");State("请先填写百炼 API Key。",true);key.Focus();return false;}
        return true;
    }
    Process StartChild(string args,bool isUsb){
        var psi=PythonInfo(args);
        var e=psi.EnvironmentVariables;
        e["DASHSCOPE_API_KEY"]=activeKey;
        if(voice!="")e["QIYE_VOICE_ID"]=voice;
        e["QIYE_TTS_MODEL"]=model;
        if(isUsb){
            e["QIYE_LLM_API_KEY"]=activeKey;
            e["QIYE_LLM_BASE_URL"]="https://dashscope.aliyuncs.com/compatible-mode/v1";
            e["QIYE_LLM_MODEL"]=Env("QIYE_BAILIAN_CHAT_MODEL")==""?"qwen-plus":Env("QIYE_BAILIAN_CHAT_MODEL");
        }
        return Process.Start(psi);
    }
    void StartGateway(){
        if(Live(server)){StopServer();return;}
        if(Selected()==""){Page("settings");State("请先选择与设备同网的地址。",true);return;}
        if(!Prepare())return;
        host=Selected();
        try{
            server=StartChild(@"ai-desktop-terminal\gateway\gateway_server.py --port 18080 --host "+host,false);
            healthy=false;tries=0;State("正在启动网关…",false);Sync();
        } catch{State("无法启动，请先完整解压文件夹。",true);}
    }
    void StopServer(){
        if(Live(server)){server.Kill();server.WaitForExit(1500);}
        server=null;healthy=false;State("网关已停止",false);Sync();
    }
    void ToggleUsb(){
        if(Live(companion)){StopUsb();return;}
        if(!Prepare())return;
        try{
            using(var ev=ExistingUsb()){
                if(ev!=null){usbStatus.Text="已有栖页 USB 后台运行";return;}
            }
            companion=StartChild(@"firmware\voice_agent.py --context",true);
            usbStatus.Text="后台已启动（语音 + 工作台 + 环境感知）";Sync();
        }catch{usbStatus.Text="启动失败，请确认文件夹完整";}
    }
    Label live35, hint35, result35, scene35;
    Button report, cancel, showFile, simulate, seed35;
    Button[] simButtons;
    Panel chart = new Surface();
    int[] week = new int[0];
    bool requesting, busyReport, autoPlaying, closing;
    async void Send35(string action){
        if(requesting || closing)return;
        requesting=true;
        try{
            if(!Live(demoTool)){
                var info=PythonInfo(@"firmware\demo_scene.py --bridge");
                info.RedirectStandardOutput=true;info.RedirectStandardInput=true;
                demoTool=Process.Start(info);
            }
            if(action=="seed")result35.Text="正在等待彩屏确认预置…";
            demoTool.StandardInput.WriteLine(action);
            demoTool.StandardInput.Flush();
            string line=await demoTool.StandardOutput.ReadLineAsync();
            if(closing)return;
            var data=json.Deserialize<Dictionary<string,object>>(line);
            if(data.ContainsKey("error")){result35.Text=(string)data["error"];return;}
            linked35=(bool)data["connected"];
            if(linked35 && data["pending"]!=null && pending.Text!=data["pending"]+" 项"){
                pending.Text=data["pending"]+" 项";
                Note("彩屏 → 电脑　已同步设备记录",(string)data["live"]);
            }
            if(!linked35){
                if(pending.Text!="—")Note("彩屏暂无回传","请检查 USB 或启动后台。");
                pending.Text="—";
            }
            live35.Text=(string)data["live"];
            live35.ForeColor=(bool)data["connected"]?green:orange;
            hint35.Text=(string)data["hint"];
            result35.Text=(string)data["feedback"];
            string scene="Demo   /   "+data["scene"];
            if(scene35.Text!=scene && (bool)data["active"])Note(scene,"模拟事件 · 请观察彩屏工作台");
            scene35.Text=scene;
            meeting=scene.Contains("会议静默");
            string phase=(string)data["phase"];
            busyReport=phase=="running"||phase=="waiting";
            autoPlaying=(bool)data["auto"];
            simulate.Text=autoPlaying?"暂停模拟":"自动播放";
            report.Text=phase=="waiting"?"确认导出周报":phase=="running"?"等彩屏回传…":"生成七天周报";
            report.Enabled=phase!="running" && !autoPlaying;
            cancel.Enabled=busyReport;showFile.Enabled=(bool)data["saved"];
            seed35.Enabled=!busyReport&&!autoPlaying;
            cancel.Visible=cancel.Enabled;
            showFile.Visible=showFile.Enabled;
            Devices();
            foreach(var b in simButtons)b.Enabled=!busyReport;
            var values=((System.Collections.IEnumerable)data["week"]).Cast<object>().Select(v=>Convert.ToInt32(v)/60).ToArray();
            total.Text=values.Length==7?values.Sum()+" 分钟":"—";
            today.Text=values.Length==7?values[6]+" 分钟":"—";
            if(!week.SequenceEqual(values)){week=values;chart.Invalidate();}
        }catch{
            if(!closing){linked35=false;pending.Text=total.Text=today.Text="—";week=new int[0];chart.Invalidate();Devices();live35.Text="彩屏工具未响应，请检查解压目录";live35.ForeColor=orange;}
        }finally{requesting=false;}
    }
    void Act35(string action){
        if(requesting){result35.Text="正在等彩屏反馈，请稍后再点";return;}
        if(action!="open"&&action!="cancel"&&action!="clear"&&!Live(companion)&&!linked35){
            using(var ev=ExistingUsb()){
                if(ev==null)ToggleUsb();
                if(ev==null&&!Live(companion)){result35.Text="请先填写密钥并启动彩屏后台";return;}
            }
        }
        Send35(action);
    }
    void OpenGuide(){
        string card=Path.Combine(root,@"ai-desktop-terminal\docs\dual-demo.html");
        if(!File.Exists(card))card=Path.Combine(root,@"..\00_双机演示卡与上手指南.html");
        if(File.Exists(card))Process.Start(new ProcessStartInfo(card){UseShellExecute=true});
        else MessageBox.Show("未找到双机演示卡文件。");
    }
    static EventWaitHandle ExistingUsb(){
        EventWaitHandle e;
        return EventWaitHandle.TryOpenExisting(@"Local\QiyeVoiceStop",out e)?e:null;
    }
    void StopUsb(){
        if(Live(companion)){
            using(var e=ExistingUsb()){if(e!=null)e.Set();}
            if(!companion.WaitForExit(1800))companion.Kill();
        }
        companion=null;usbStatus.Text="USB 后台未启动";Sync();
    }
    void Sync(){
        bool g=Live(server),u=Live(companion);
        run.Text=g?"停止网关":"启动网关";
        usb.Text=u?"停止 USB 后台":"启动 USB 后台";
        nets.Enabled=refresh.Enabled=!g;
        voiceButton.Enabled=key.Enabled=remember.Enabled=!g&&!u;Devices();
    }
    static bool Ready(string ip){
        var req=(HttpWebRequest)WebRequest.Create("http://"+ip+":18080/health");
        req.Proxy=null;req.Timeout=550;req.ReadWriteTimeout=550;
        using(var res=req.GetResponse())
        using(var reader=new StreamReader(res.GetResponseStream())){
            var o=json.Deserialize<Dictionary<string,object>>(reader.ReadToEnd());
            var agent=(Dictionary<string,object>)o["qiye_agent"];
            return (string)o["service"]=="esp32-ai-desktop-gateway" && (bool)agent["available"] && (string)o["provider"]=="bailian";
        }
    }
    void Poll(){
        if(server!=null && !Live(server)){server=null;State("网关已退出，请检查 18080 端口或刷新地址。",true);Sync();}
        if(companion!=null && !Live(companion)){companion=null;usbStatus.Text="USB 后台已退出";Sync();}
        if(!Live(server)||healthy)return;
        try{healthy=Ready(host);}catch{}
        if(healthy)State("网关已就绪 · 等待设备请求",false);
        else if(++tries==15)State("服务未就绪，请检查地址或端口。",true);
    }

    readonly TextBox boardIP = new TextBox();
    readonly string boardFile = Path.Combine(home,"display42.txt");
    Label boardStatus;
    Button[] actions42;

    static string BoardRequest(string address, string action) {
        string path = action=="seed" ? "/api/demo-seed" : "/api/tasks";
        var req=(HttpWebRequest)WebRequest.Create("http://"+address+path);
        req.Proxy=null; req.AllowAutoRedirect=false; req.KeepAlive=false;
        req.Timeout=6000; req.ReadWriteTimeout=6000;
        if(action!="list"){
            long now=DateTimeOffset.UtcNow.ToUnixTimeSeconds();
            string payload=action=="seed" ? json.Serialize(new {epoch=now})
                : json.Serialize(new {title="整理发布要点",minutes=1,due=now+30});
            var bytes=Encoding.UTF8.GetBytes(payload);
            req.Method="POST";req.ContentType="application/json";req.ContentLength=bytes.Length;
            using(var output=req.GetRequestStream())output.Write(bytes,0,bytes.Length);
        }
        WebResponse response;
        try{response=req.GetResponse();}
        catch(WebException ex){if(ex.Response==null)throw;response=ex.Response;}
        using(response)
        using(var reader=new StreamReader(response.GetResponseStream(),Encoding.UTF8)){
            var data=json.Deserialize<Dictionary<string,object>>(reader.ReadToEnd());
            if((int)((HttpWebResponse)response).StatusCode!=200)
                return data.ContainsKey("message") ? (string)data["message"] : "设备未接受操作，请检查固件版本";
            if(action=="seed" && data.ContainsKey("ok") && true.Equals(data["ok"]))
                return "预置完成 · 已写入七天专注、任务、便签和奶蛙记录";
            if(action!="seed" && data.ContainsKey("tasks")){
                var items=((System.Collections.IEnumerable)data["tasks"]).Cast<Dictionary<string,object>>().ToArray();
                if(action=="focus")return "已安排 · 约 30 秒后提醒，响铃时长按 KEY 开始专注";
                bool found=items.Any(t=>Convert.ToString(t["title"])=="整理发布要点");
                return "已连接 · 待办 "+items.Length+" 项 · "+(found?"「示例任务」在列":"暂无「示例任务」");
            }
            return "请核对反射屏地址和固件版本";
        }
    }
    readonly CheckBox wired42=new CheckBox();
    static string Usb42(string action, byte[] input=null){
        var psi=PythonInfo("usb42.py "+action);
        psi.RedirectStandardInput=input!=null;
        psi.RedirectStandardOutput=true;
        psi.StandardOutputEncoding=Encoding.UTF8;
        using(var child=Process.Start(psi)){
            var output=child.StandardOutput.ReadToEndAsync();
            if(input!=null){
                child.StandardInput.BaseStream.Write(input,0,input.Length);
                child.StandardInput.Close();
            }
            if(!child.WaitForExit(input==null?11000:36000)){
                child.Kill();
                return "USB 超时，请先刷新待办";
            }
            var message=output.Result.Trim();
            return message.Length==0?"无法读取 USB 响应，请检查交付包是否完整":message;
        }
    }
    async void Run42(string action){
        IPAddress ip;
        string value=boardIP.Text.Trim();
        if(value.StartsWith("http://",StringComparison.OrdinalIgnoreCase))value=value.Substring(7);
        value=value.TrimEnd('/');
        bool wired=wired42.Checked;
        if(!wired && (!IPAddress.TryParse(value,out ip)||ip.AddressFamily!=AddressFamily.InterNetwork||value!=ip.ToString())){
            Page("settings");Note("请填写反射屏地址","双击 BOOT → 网页入口，查看设备地址。");return;
        }
        if(action=="web"){Process.Start(new ProcessStartInfo("http://"+value+"/"){UseShellExecute=true});return;}
        wired42.Enabled=boardIP.Enabled=false;
        foreach(var button in actions42)button.Enabled=false;
        if(action=="focus")focusSent=DateTime.UtcNow;
        boardStatus.Text="正在连接反射屏…";
        try{
            string result=await System.Threading.Tasks.Task.Run(()=>wired?Usb42(action):BoardRequest(value,action));
            if(IsDisposed)return;
            BoardResult(result);
            if(!wired)try{File.WriteAllText(boardFile,value);}catch(IOException){}catch(UnauthorizedAccessException){}
        }catch(Exception){
            if(!IsDisposed)BoardResult(wired?"无法启动 USB 工具，请检查交付包":action=="list"?"连接失败，请核对反射屏地址及同一局域网":"未收到确认，先刷新待办，避免重复写入");
        }finally{
            if(!IsDisposed){wired42.Enabled=true;boardIP.Enabled=!wired;foreach(var button in actions42)button.Enabled=true;}
        }
    }
    Center(){
        AutoScaleMode=AutoScaleMode.None;
        Font=new Font("Microsoft YaHei UI",10);
        Text="栖页 QIYE  ·  双机控制中心";
        ClientSize=new Size(1080,730);AutoScroll=true;AutoScrollMinSize=ClientSize;
        BackColor=cream;DoubleBuffered=true;StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedSingle;MaximizeBox=false;
        Directory.CreateDirectory(home);
        LayoutDesk();
        activeKey=UserKey();
        credential.Text=activeKey==""?"首次使用请粘贴密钥":"已读取环境变量，留空即可";
        if(File.Exists(secret)){
            try{activeKey=Unprotect(File.ReadAllBytes(secret));remember.Checked=true;credential.Text="已读取本机加密密钥，留空即可";}catch{}
        }
        LoadVoice();
        Scan();Sync();
        Shown+=(s,e)=>{Send35("tick");Note("控制中心已就绪","选择左侧设备，查看状态和快捷操作。");};
        timer.Interval=700;timer.Tick+=(s,e)=>{Poll();Devices();UpdateClock42();Send35("tick");};timer.Start();
        FormClosing+=(s,e)=>{
            closing=true;timer.Stop();
            if(Live(demoTool)){
                try{demoTool.StandardInput.Close();}catch{}
            }
            StopUsb();StopServer();
        };
    }
    [STAThread]
    static int Main(string[] args){
        if(args.Length==1 && args[0]=="--self-test"){
            try{
                if(Unprotect(Protect("offline"))!="offline")return 1;
                Addresses();
                var test=PythonInfo("smoke.py");
                using(var p=Process.Start(test)){
                    if(!p.WaitForExit(35000)){p.Kill();return 2;}
                    return p.ExitCode;
                }
            } catch{return 3;}
        }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        bool first;
        using(var guard=new Mutex(true,@"Local\QiyeDualCenter",out first)){
            if(!first){MessageBox.Show("栖页控制中心已打开，请从任务栏切换。");return 0;}
            Application.Run(new Center());
        }
        return 0;
    }
}
