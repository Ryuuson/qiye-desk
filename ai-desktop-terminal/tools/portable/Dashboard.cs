using System.Text;
using System.Diagnostics;
using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

partial class Center {
    static Color C(int n){return Color.FromArgb(n>>16,(n>>8)&255,n&255);}
    static readonly Color cream=C(0xF4F0E9), card=C(0xFFFEFA), soft=C(0xF7F3ED), peach=C(0xFF8044), muted=C(0x766E65);
    static Font Face(float size,bool bold=false){return new Font("Microsoft YaHei UI",size,bold?FontStyle.Bold:FontStyle.Regular,GraphicsUnit.Pixel);}
    static void Round(Graphics g,Color c,int x,int y,int w,int h,int radius,Color? outline=null){
        int r=radius*2;
        using(var path=new GraphicsPath()){
            path.AddArc(x,y,r,r,180,90);path.AddArc(x+w-r,y,r,r,270,90);
            path.AddArc(x+w-r,y+h-r,r,r,0,90);path.AddArc(x,y+h-r,r,r,90,90);path.CloseFigure();
            using(var brush=new SolidBrush(c))g.FillPath(brush,path);
            if(outline.HasValue)using(var pen=new Pen(outline.Value))g.DrawPath(pen,path);
        }
    }
    static void Write(Graphics g,string s,int x,int y,int w,int h,int size,Color c,bool bold=false,bool center=false){
        using(var f=Face(size,bold))TextRenderer.DrawText(g,s,f,new Rectangle(x,y,w,h),c,TextFormatFlags.VerticalCenter|TextFormatFlags.NoPadding|TextFormatFlags.SingleLine|TextFormatFlags.EndEllipsis|(center?TextFormatFlags.HorizontalCenter:TextFormatFlags.Left));
    }
    class Surface:Panel{
        public Surface(){DoubleBuffered=true;BackColor=card;}
    }
    class KeyButton:Button{
        public string sub="",kind="";
        public bool selected,online;
        public Color fill=soft;
        bool hover;
        public KeyButton(){FlatStyle=FlatStyle.Flat;FlatAppearance.BorderSize=0;Cursor=Cursors.Hand;DoubleBuffered=true;}
        protected override void OnMouseEnter(EventArgs e){base.OnMouseEnter(e);hover=true;Invalidate();}
        protected override void OnMouseLeave(EventArgs e){base.OnMouseLeave(e);hover=false;Invalidate();}
        protected override void OnPaint(PaintEventArgs e){
            var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;g.Clear(Parent.BackColor);
            bool device=kind=="screen"||kind=="mono";
            var bg=selected?C(0xfff3e9):hover&&Enabled?(fill==peach?C(0xff9867):C(0xf2e8dd)):fill;
            Round(g,bg,1,1,Width-3,Height-3,13,device||Focused?(selected||Focused?C(0xffaa79):C(0xebe3d8)):(Color?)null);
            Color fg=Enabled?ForeColor:C(0xb9afa2);
            if(device){
                using(var pen=new Pen(selected?orange:ink,1.8f)){
                    g.DrawRectangle(pen,17,26,22,kind=="screen"?15:19);
                    if(kind=="screen"){g.DrawLine(pen,28,41,28,46);g.DrawLine(pen,22,46,34,46);}
                    else g.DrawLines(pen,new[]{new Point(20,40),new Point(26,34),new Point(30,38),new Point(34,35)});
                    g.DrawLines(pen,new[]{new Point(Width-26,30),new Point(Width-21,35),new Point(Width-26,40)});
                }
                Write(g,Text,54,12,165,24,15,fg,true);
                using(var b=new SolidBrush(online?C(0x679671):C(0xc7bfb6)))g.FillEllipse(b,55,44,8,8);
                Write(g,sub,70,37,160,22,12,muted);
            }else if(sub!=""){
                using(var pen=new Pen(Enabled?orange:muted,1.7f)){
                    g.TranslateTransform(15,14);
                    switch(kind){
                        case "box":g.DrawPolygon(pen,new[]{new Point(1,5),new Point(10,0),new Point(19,5),new Point(19,15),new Point(10,20),new Point(1,15)});g.DrawLines(pen,new[]{new Point(1,5),new Point(10,10),new Point(19,5)});g.DrawLine(pen,10,10,10,20);break;
                        case "play":g.DrawEllipse(pen,1,1,18,18);g.DrawPolygon(pen,new[]{new Point(8,6),new Point(14,10),new Point(8,14)});break;
                        case "clock":g.DrawEllipse(pen,1,1,18,18);g.DrawLines(pen,new[]{new Point(10,5),new Point(10,11),new Point(14,13)});break;
                        case "moon":g.DrawArc(pen,0,0,19,19,15,245);g.DrawArc(pen,8,-6,17,19,73,122);break;
                        default:g.DrawRectangle(pen,2,1,15,18);g.DrawLine(pen,5,7,14,7);g.DrawLine(pen,5,12,12,12);break;
                    }
                    g.ResetTransform();
                }
                Write(g,Text,15,39,Width-24,24,14,fg,true);Write(g,sub,15,63,Width-22,22,12,muted);
            }else Write(g,Text,4,0,Width-8,Height,14,fg,true,true);
        }
    }
    Label L(Control p,string s,int x,int y,int w,int size=14,bool bold=false,int h=26){
        var l=new Label{Text=s,Font=Face(size,bold),ForeColor=bold?ink:muted,AutoEllipsis=true,TextAlign=ContentAlignment.MiddleLeft};
        l.SetBounds(x,y,w,h);p.Controls.Add(l);return l;
    }
    KeyButton B(Control p,string text,int x,int y,int w,Action click,int h=41,bool primary=false,string kind="",string sub=""){
        var b=new KeyButton{Text=text,kind=kind,sub=sub,fill=primary?peach:soft,ForeColor=ink};
        b.SetBounds(x,y,w,h);b.Click+=(s,e)=>click();p.Controls.Add(b);return b;
    }
    Panel Area(int x,int y,int w,int h){
        var p=new Surface();p.SetBounds(x,y,w,h);Controls.Add(p);return p;
    }
    protected override void OnPaint(PaintEventArgs e){
        base.OnPaint(e);
        var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
        g.TranslateTransform(AutoScrollPosition.X,AutoScrollPosition.Y);
        foreach(var r in new[]{new Rectangle(27,80,294,530),new Rectangle(339,80,713,331),new Rectangle(339,429,713,181),new Rectangle(27,628,1025,79)}){
            Round(g,C(0xe9e1d5),r.X,r.Y+4,r.Width,r.Height,23);
            Round(g,card,r.X,r.Y,r.Width,r.Height,23,C(0xeae1d5));
        }
    }
    Panel main35,main42,tools35,tools42,prefs,connections,events,historyPane;
    KeyButton quietTile,d35,d42,settings,historyBtn,power42;
    Label overall,petLine,total,today,pending,logHead,logBody,historyText,summary42,subtitle42,backLabel;
    bool is42,linked35,linked42,playing,meeting;
    string pane="home";
    readonly List<string> log=new List<string>();
    readonly System.Windows.Forms.Timer motion=new System.Windows.Forms.Timer();
    readonly int[] idle={0,0,1,1,2,3,4,4,5,5,0,0,0,0,0,0},laugh={0,1,2,3,2,3,4,4,1,0};
    int frame;
    Image sprite;
    Stream spriteStream;
    void BuildPet(){
        spriteStream=typeof(Center).Assembly.GetManifestResourceStream("naifrog.png");
        sprite=Image.FromStream(spriteStream);
        var pet=Area(57,128,234,188);pet.Cursor=Cursors.Hand;
        pet.Paint+=(s,e)=>{
            var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
            Round(g,C(0xfff1e4),35,10,164,164,82,C(0xffdcc5));
            using(var pen=new Pen(C(0xffd6bd),2))g.DrawArc(pen,45,20,144,144,204,108);
            using(var b=new SolidBrush(C(0xe5dacf)))g.FillEllipse(b,73,168,90,10);
            Write(g,"✦",195,30,25,28,22,peach);Write(g,"✦",12,102,22,24,17,peach);
            g.InterpolationMode=InterpolationMode.HighQualityBicubic;
            g.DrawImage(sprite,new Rectangle(34,2,166,180),(playing?laugh:idle)[frame]*192,playing?4*208:0,192,208,GraphicsUnit.Pixel);
        };
        petLine=L(this,"今天也陪你一起专注。",49,316,250,14,true);petLine.BackColor=card;petLine.TextAlign=ContentAlignment.MiddleCenter;petLine.ForeColor=C(0x795c43);
        pet.Click+=(s,e)=>{frame=0;playing=true;motion.Interval=135;petLine.Text="摸摸收到，继续加油！";pet.Invalidate();};
        motion.Interval=150;
        motion.Tick+=(s,e)=>{
            if(++frame>=(playing?laugh:idle).Length){
                frame=0;
                if(playing){playing=false;motion.Interval=150;petLine.Text="今天也陪你一起专注。";}
            }
            pet.Invalidate();
        };
        motion.Start();
        FormClosed+=(s,e)=>{motion.Dispose();sprite.Dispose();spriteStream.Dispose();};
    }
    void Note(string title,string desc){
        if(String.IsNullOrWhiteSpace(title)||logHead==null||closing)return;
        if(logHead.Text==title&&logBody.Text==desc)return;
        logHead.Text=title;logBody.Text=desc;
        log.Insert(0,DateTime.Now.ToString("HH:mm:ss")+"    "+title+"    "+desc);
        if(log.Count>7)log.RemoveAt(7);
        historyText.Text=string.Join("\n\n",log);
    }
    void Devices(){
        d35.online=linked35;d42.online=linked42;
        d35.sub=linked35?"USB · 已连接":"USB · 暂无回传";
        d42.sub=(wired42.Checked?"USB":"局域网")+(linked42?" · 上次通信成功":" · 待检查");
        d35.Invalidate();d42.Invalidate();
        quietTile.Text=meeting?"解除静默":"会议静默";
        overall.Text=linked35&&linked42?"●  双机已响应":linked35||linked42?"●  1 台已响应":"●  等待连接";
        overall.ForeColor=linked35||linked42?green:muted;
        backLabel.Text=is42?(healthy?"语音网关已就绪":Live(server)?"网关启动中":"语音网关未启动"):(Live(companion)?"彩屏后台运行中":linked35?"外部后台运行中":"彩屏后台未启动");
        bool external=linked35&&!Live(companion);
        usb.Text=external?"后台已连接":Live(companion)?"停止 USB 后台":"启动 USB 后台";
        usb.Enabled=!external;
        power42.Text=Live(server)?"停止网关":"启动网关";
    }
    void Page(string next){
        pane=next;
        bool config=pane=="settings",hist=pane=="log";
        main35.Visible=!config&&!hist&&!is42;main42.Visible=!config&&!hist&&is42;
        prefs.Visible=connections.Visible=config;
        historyPane.Visible=hist;
        events.Visible=!config&&!is42&&pane=="demo";
        tools35.Visible=!config&&!is42&&!events.Visible;
        tools42.Visible=!config&&is42;
        settings.Text=config?"返回首页":"设置";
        historyBtn.Text=hist?"收起记录":"展开记录";
        usb.Visible=!is42;power42.Visible=is42;
        d35.selected=!is42;d42.selected=is42;
        Devices();
    }
    void SelectDevice(bool other){
        is42=other;Page("home");
        if(other)Note("4.2 寸反射屏",boardStatus.Text);
        else Note("3.5B 彩屏",live35.Text);
    }
    void DrawWeek(object sender,PaintEventArgs e){
        var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
        for(int i=0;i<4;i++)using(var p=new Pen(C(0xf0e9df)))g.DrawLine(p,0,124-31*i,655,124-31*i);
        if(week.Length!=7){Write(g,"连接彩屏后显示七天专注记录",0,45,650,35,15,muted,false,true);return;}
        int peak=Math.Max(1,week.Max());
        for(int i=0;i<7;i++){
            int x=46+i*93,h=Math.Max(2,week[i]*100/peak);
            var c=i==6?peach:C(0xefceb5);
            Round(g,c,x-21,124-h,42,h,Math.Min(7,h/2));
            Write(g,week[i].ToString(),x-40,101-h,80,21,14,i==6?orange:ink,true,true);
            Write(g,i==6?"今天":DateTime.UtcNow.AddHours(8).AddDays(i-6).ToString("MM/dd"),x-40,126,80,23,12,muted,false,true);
        }
    }
    Label Metric(int x,string label){
        L(main35,label,x,57,160,13);
        return L(main35,"—",x,81,177,24,true,38);
    }
    Panel preview42;
    DateTime remindAt=DateTime.MinValue,focusSent;
    string clock42="01:00";
    void UpdateClock42(){
        if(remindAt==DateTime.MinValue)return;
        int left=Math.Max(0,(int)Math.Ceiling((remindAt-DateTime.UtcNow).TotalSeconds));
        string value=left>0?"00:"+left.ToString("00"):"01:00";
        if(value!=clock42){
            clock42=value;
            if(left==0)subtitle42.Text="预计提醒已到 · 请看反射屏";
            preview42.Invalidate();
        }
    }
    void Preview42(Graphics g){
        g.SmoothingMode=SmoothingMode.AntiAlias;
        Round(g,C(0x262a25),0,0,658,99,17);
        Write(g,remindAt==DateTime.MinValue?"专注时长":clock42=="01:00"?"专注时长":"预计提醒倒计时",455,10,180,22,12,C(0xffb884),false,true);
        Write(g,clock42,455,29,180,58,42,card,true,true);
    }
    void Reset42(){
        remindAt=DateTime.MinValue;clock42="01:00";
        subtitle42.Text="可安排的专注";
        preview42.Invalidate();
    }
    class DeviceTask {
        public uint id,revision,minutes,due;
        public string title;
        public bool done;
        public string op;
        public override string ToString(){return (done?"✓  ":"")+title;}
    }
    class TaskResponse {
        public string error {get;set;}
        public DeviceTask[] rows {get;set;}
    }
    static TaskResponse SendTask(bool reflective,DeviceTask task){
        var psi=PythonInfo("task_usb.py "+(reflective?"42":"35"));
        psi.RedirectStandardInput=psi.RedirectStandardOutput=true;
        psi.StandardOutputEncoding=Encoding.UTF8;
        using(var child=Process.Start(psi)){
            var data=Encoding.UTF8.GetBytes(new System.Web.Script.Serialization.JavaScriptSerializer().Serialize(task));
            child.StandardInput.BaseStream.Write(data,0,data.Length);
            child.StandardInput.Close();
            var output=child.StandardOutput.ReadToEndAsync();
            if(!child.WaitForExit(14000)){child.Kill();throw new TimeoutException();}
            return new System.Web.Script.Serialization.JavaScriptSerializer().Deserialize<TaskResponse>(output.Result);
        }
    }
    void WifiSetup42(){
        using(var form=new Form{Text="栖页  ·  4.2 寸反射屏",ClientSize=new Size(510,338),
              Font=Face(15),BackColor=cream,StartPosition=FormStartPosition.CenterParent,
              FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false}){
            L(form,"USB 配网",24,16,280,21,true,34);
            L(form,"使用 2.4 GHz 网络。保存后反射屏将重启，请先结束专注。",24,54,466,15);
            L(form,"Wi-Fi 名称",24,100,110,15,true);
            L(form,"密码",24,151,110,15,true);
            var ssid=new TextBox{MaxLength=32,Font=Face(17)};
            var pass=new TextBox{MaxLength=64,Font=Face(17),UseSystemPasswordChar=true};
            ssid.SetBounds(139,98,342,32);pass.SetBounds(139,149,342,32);
            form.Controls.Add(ssid);form.Controls.Add(pass);
            var show=new CheckBox{Text="显示密码"};show.SetBounds(138,181,140,30);
            show.CheckedChanged+=(s,e)=>pass.UseSystemPasswordChar=!show.Checked;
            form.Controls.Add(show);
            var info=L(form,"开放网络可留空密码。仅更新网络配置，保留设备记录。",24,214,462,14,false,48);
            var back=B(form,"关闭",192,273,115,form.Close,44);
            var save=B(form,"保存并连接",318,273,164,()=>{},44,true);
            form.AcceptButton=save;
            form.FormClosing+=(s,e)=>{if(!save.Enabled && e.CloseReason==CloseReason.UserClosing)e.Cancel=true;};
            save.Click+=async (s,e)=>{
                int n=Encoding.UTF8.GetByteCount(ssid.Text);
                if(n==0 || n>32){info.Text="请输入 1–32 字节的网络名称，中文通常每字占 3 字节。";return;}
                var input=Encoding.UTF8.GetBytes(json.Serialize(new[]{ssid.Text,pass.Text}));
                save.Enabled=back.Enabled=ssid.Enabled=pass.Enabled=show.Enabled=false;
                show.Checked=false;
                info.Text="正在配网，请保持 USB 连接。等待重启和获取 IP 约需 30 秒。";
                try{
                    var result=await System.Threading.Tasks.Task.Run(()=>Usb42("wifi",input));
                    info.Text=result;
                    if(result.StartsWith("已连接 Wi-Fi · ")){
                        boardIP.Text=result.Substring("已连接 Wi-Fi · ".Length);
                        pass.Clear();
                        back.Text="完成";
                    }
                    Note("反射屏配网",result);
                } catch(Exception){info.Text="配网工具未能完成，请检查 USB 和免安装包。";}
                finally{
                    Array.Clear(input,0,input.Length);
                    save.Enabled=back.Enabled=ssid.Enabled=pass.Enabled=show.Enabled=true;
                }
            };
            form.ShowDialog(this);
        }
    }
    void TaskManager(){
        bool reflective=is42;
        if(reflective && !wired42.Checked){Run42("web");return;}
        using(var form=new Form{Text="栖页  ·  任务管理",ClientSize=new Size(760,446),
              Font=Face(15),BackColor=cream,StartPosition=FormStartPosition.CenterParent,
              FormBorderStyle=FormBorderStyle.FixedDialog,MaximizeBox=false,MinimizeBox=false}){
            var area=new Panel{BackColor=card};area.SetBounds(16,16,728,362);form.Controls.Add(area);
            L(area,reflective?"4.2 寸  ·  反射屏":"3.5B  ·  彩屏",18,16,190,18,true,34);
            var list=new ListBox{Font=Face(16),BorderStyle=BorderStyle.None,BackColor=soft,
                ForeColor=ink,IntegralHeight=false,HorizontalScrollbar=true,DrawMode=DrawMode.OwnerDrawFixed,ItemHeight=33};
            list.DrawItem+=(s,e)=>{
                if(e.Index<0)return;
                bool selected=(e.State&DrawItemState.Selected)!=0;
                using(var brush=new SolidBrush(selected?ink:soft))e.Graphics.FillRectangle(brush,e.Bounds);
                TextRenderer.DrawText(e.Graphics,list.Items[e.Index].ToString(),list.Font,
                  new Rectangle(8,e.Bounds.Y,list.Width-16,33),selected?card:ink,
                  TextFormatFlags.VerticalCenter|TextFormatFlags.EndEllipsis|TextFormatFlags.NoPrefix);
            };
            list.SetBounds(18,66,278,276);area.Controls.Add(list);
            var heading=L(area,"新增任务",322,17,236,18,true,32);
            L(area,"任务名称",322,62,160);
            var title=new TextBox{Font=Face(17),MaxLength=95};title.SetBounds(322,92,384,32);area.Controls.Add(title);
            L(area,"专注分钟",322,140,106);L(area,"提醒时间（北京时间）",440,140,260);
            var mins=new NumericUpDown{Minimum=1,Maximum=120,Value=25};mins.SetBounds(322,172,98,34);area.Controls.Add(mins);
            var due=new DateTimePicker{MinDate=new DateTime(2000,1,1),ShowCheckBox=true,Format=DateTimePickerFormat.Custom,CustomFormat="yyyy-MM-dd HH:mm:ss"};
            due.SetBounds(440,172,266,34);area.Controls.Add(due);
            L(area,"勾选时间开启提醒，取消勾选清除提醒。",322,207,393,13);
            L(area,reflective?"手机管理    双击 BOOT → 网页入口，同网打开屏上地址":"手机管理    连接 QIYE-Desk  ·  密码 qiye2026\r\n浏览器打开 192.168.4.1",322,245,398,13,false,44);
            var status=L(form,"",22,386,718,14,true,43);
            var epoch=new DateTime(1970,1,1,8,0,0);
            bool busy=false;
            var save=B(area,"保存到设备",541,299,165,()=>{},43,true);
            var del=B(area,"删除",322,299,90,()=>{});
            Action select=()=>{
                var t=list.SelectedItem as DeviceTask;
                heading.Text=t==null?"新增任务":t.done?"编辑已完成任务":"编辑任务";
                title.Text=t==null?"":t.title;
                mins.Value=t==null||t.minutes==0?25:t.minutes;
                due.Value=t!=null && t.due!=0?epoch.AddSeconds(t.due):DateTime.UtcNow.AddHours(8).AddMinutes(10);
                due.Checked=t!=null && t.due!=0;
                del.Enabled=t!=null;
            };
            list.SelectedIndexChanged+=(s,e)=>select();
            B(area,"＋ 新增",604,13,102,()=>{list.ClearSelected();select();title.Focus();},38);
            Func<string,System.Threading.Tasks.Task> run=async op=>{
                var old=list.SelectedItem as DeviceTask;
                var t=new DeviceTask{op=op,id=old==null?0:old.id,revision=old==null?0:old.revision,
                  minutes=(uint)mins.Value,title=title.Text.Trim(),due=due.Checked?(uint)(due.Value-epoch).TotalSeconds:0};
                if(op=="s"){
                    if(t.title=="" || Encoding.UTF8.GetByteCount(t.title)>95){status.Text="请输入名称，最多约 31 个汉字。";return;}
                    if(t.due!=0 && (old==null||old.due!=t.due) && (due.Value<=DateTime.UtcNow.AddHours(8)||due.Value.Year>2099)){
                        status.Text="请选择未来的提醒时间，最晚到 2099 年。";return;
                    }
                }
                if(op=="d"){
                    if(old==null || MessageBox.Show(form,"删除「"+old.title+"」？","删除任务",MessageBoxButtons.YesNo)!=DialogResult.Yes)return;
                    t=old;t.op="d";
                }
                busy=true;area.Enabled=false;
                status.Text=op=="list"?"正在读取设备任务…":"正在等待设备确认…";
                bool saved=false;
                try{
                    var response=await System.Threading.Tasks.Task.Run(()=>SendTask(reflective,t));
                    if(response.error!=null){status.Text=response.error;if(op!="list")save.Enabled=del.Enabled=false;return;}
                    if(op!="list"){
                        saved=true;status.Text="设备已确认，正在刷新…";
                        response=await System.Threading.Tasks.Task.Run(()=>SendTask(reflective,new DeviceTask{op="list"}));
                        if(response.error!=null){status.Text="设备已确认，请手动刷新列表。";return;}
                    }
                    list.Items.Clear();list.Items.AddRange(response.rows);
                    select();
                    status.Text=(op=="list"?"已读取":op=="d"?"已删除":"已保存")+"  ·  设备共 "+response.rows.Length+" 项任务";
                }catch{save.Enabled=del.Enabled=false;status.Text=saved?"设备已确认，请刷新列表。":"未收到确认，请检查 USB 和固件版本，先刷新再操作。";}
                finally{busy=false;area.Enabled=true;if(saved && status.Text.Contains("请"))save.Enabled=del.Enabled=false;}
            };
            B(area,"刷新",205,13,91,async ()=>{await run("list");if(status.Text.StartsWith("已读取"))save.Enabled=true;},38);
            save.Click+=async(s,e)=>await run("s");
            del.Click+=async(s,e)=>await run("d");
            form.FormClosing+=(s,e)=>e.Cancel=busy;
            form.Shown+=async(s,e)=>await run("list");
            form.ShowDialog(this);
        }
    }
    void LayoutDesk(){
        var word=L(this,"QIYE",28,19,85,29,true,40);word.ForeColor=C(0xfa7336);
        L(this,"栖页",112,20,70,24,true,40);
        L(this,"│   双机控制中心",181,27,180,15);
        B(this,"任务管理",523,20,132,TaskManager,41,true);
        overall=L(this,"",675,27,132,14,true);
        guideBtn=B(this,"操作指南",810,20,126,OpenGuide);
        settings=B(this,"设置",944,20,107,()=>Page(pane=="settings"?"home":"settings"));
        var top=Area(48,96,251,32);
        L(top,"我的设备",0,0,128,18,true,31);
        L(top,"设备切换",183,2,68,12);
        BuildPet();
        var side=Area(43,350,262,240);
        d35=B(side,"3.5B  彩屏",0,0,262,()=>SelectDevice(false),72,false,"screen");
        d42=B(side,"4.2 寸  反射屏",0,81,262,()=>SelectDevice(true),72,false,"mono");
        d35.fill=d42.fill=card;
        backLabel=L(side,"",6,186,131,13);
        usb=B(side,"启动 USB 后台",132,178,130,ToggleUsb);
        power42=B(side,"启动网关",132,178,130,StartGateway);
        var bottom=Area(49,639,981,58);
        bottom.Paint+=(s,e)=>{
            var g=e.Graphics;g.SmoothingMode=SmoothingMode.AntiAlias;
            Round(g,C(0xffebda),0,8,41,41,13);
            using(var pen=new Pen(orange,1.8f))g.DrawLines(pen,new[]{new Point(10,29),new Point(16,29),new Point(19,20),new Point(23,37),new Point(26,29),new Point(32,29)});
        };
        logHead=L(bottom,"",56,1,795,14,true);logBody=L(bottom,"",56,28,795,13);
        historyBtn=B(bottom,"展开记录",862,8,118,()=>Page(pane=="log"?"home":"log"));
        historyBtn.fill=card;historyBtn.ForeColor=orange;
        historyPane=Area(363,96,665,300);
        L(historyPane,"最近操作",0,0,240,18,true,34);
        historyText=L(historyPane,"",0,40,660,13,false,255);historyText.TextAlign=ContentAlignment.TopLeft;

        main35=Area(363,96,665,300);
        L(main35,"七天专注",2,4,155,20,true,34);
        report=B(main35,"生成七天周报",506,0,157,()=>Act35("report"),44,true);
        cancel=B(main35,"取消",431,0,69,()=>Act35("cancel"),44);
        showFile=B(main35,"打开已存周报",284,0,140,()=>Act35("open"),44);
        cancel.Visible=showFile.Visible=cancel.Enabled=showFile.Enabled=false;
        total=Metric(2,"近七天");today=Metric(222,"今天");pending=Metric(448,"待办");
        chart.SetBounds(4,121,655,151);chart.BackColor=card;chart.Paint+=DrawWeek;main35.Controls.Add(chart);
        live35=L(main35,"等待彩屏回传",2,274,655,12);
        hint35=new Label();result35=new Label();usbStatus=new Label();
        hint35.TextChanged+=(s,e)=>Note("彩屏工作台",hint35.Text);
        result35.TextChanged+=(s,e)=>Note(result35.Text,hint35.Text);
        usbStatus.TextChanged+=(s,e)=>Note("彩屏后台",usbStatus.Text);
        tools35=Area(363,444,665,151);
        L(tools35,"快捷操作",1,0,180,18,true,32);
        L(tools35,"3.5B  彩屏",584,2,81,13);
        seed35=B(tools35,"预置数据",0,47,158,()=>Act35("seed"),100,false,"box","替换彩屏记录");
        B(tools35,"工作台",168,47,158,()=>Page("demo"),100,false,"play","模拟电脑事件");
        quietTile=B(tools35,"会议静默",336,47,158,()=>{if(!busyReport){Page("demo");Act35(meeting?"resume":"meeting");}else Note("周报进行中","先完成或取消周报，再模拟会议。");},100,false,"moon","进入或解除");
        B(tools35,"联动记录",504,47,158,()=>Page("log"),100,false,"file","查看最近操作");
        events=Area(363,444,665,151);
        scene35=L(events,"Demo · 模拟事件",1,0,500,16,true,34);
        B(events,"返回快捷操作",516,0,145,()=>Page("home"),36);
        simulate=B(events,"自动播放",0,47,153,()=>Act35("auto"),42,true);
        simButtons=new[]{simulate,B(events,"会议静默",165,47,150,()=>Act35("meeting")),
            B(events,"解除静默",327,47,158,()=>Act35("resume")),B(events,"退出模拟",497,47,165,()=>Act35("clear")),
            B(events,"运行",0,99,206,()=>Act35("run")),B(events,"等待确认",219,99,215,()=>Act35("wait")),
            B(events,"任务完成",447,99,215,()=>Act35("done"))};
        main42=Area(363,96,665,300);tools42=Area(363,444,665,151);
        L(main42,"反射屏 · 桌边专注",0,4,400,19,true,34);
        L(main42,"设备待办",2,54,170,13);
        summary42=L(main42,"待读取",2,77,205,23,true,37);
        L(main42,"专注时长",222,54,170,13);
        L(main42,"1 分钟",222,77,170,23,true,37);
        L(main42,"提醒延时",448,54,170,13);
        L(main42,"30 秒",448,77,170,23,true,37);
        preview42=new Surface();preview42.SetBounds(2,124,660,101);
        preview42.Paint+=(s,e)=>Preview42(e.Graphics);main42.Controls.Add(preview42);
        subtitle42=L(preview42,"可安排的专注",23,14,419,18,true,31);
        subtitle42.BackColor=C(0x262a25);subtitle42.ForeColor=card;
        boardStatus=L(preview42,"刷新待办，查看反射屏连接状态。",23,45,422,13,false,41);
        boardStatus.BackColor=C(0x262a25);boardStatus.ForeColor=C(0xffd3b8);
        L(main42,"提醒响起时，在反射屏长按 KEY 开始计时。",2,249,429,14);
        L(tools42,"快捷操作",1,0,180,18,true,32);L(tools42,"4.2 寸反射屏",566,2,99,13);
        actions42=new Button[]{
            B(main42,"刷新待办",509,0,151,()=>Run42("list")),
            B(tools42,"USB 配网",504,47,158,()=>{if(wired42.Checked)WifiSetup42();else Run42("web");},100,false,"file","连接 Wi-Fi"),
            B(tools42,"预置数据",0,47,158,()=>Run42("seed"),100,false,"box","替换反射屏记录"),
            B(main42,"安排 1 分钟专注",466,240,194,()=>Run42("focus"),46,true)};
        B(tools42,"连接方式",168,47,158,()=>Page("settings"),100,false,"clock","USB 或局域网");
        B(tools42,"按键指南",336,47,158,OpenGuide,100,false,"play","KEY 与 BOOT");

        prefs=Area(363,96,665,300);connections=Area(363,444,665,151);
        L(prefs,"语音与连接设置",0,2,305,19,true,32);
        L(prefs,"百炼 API Key",1,45,155,15,true);
        credential=L(prefs,"",186,45,465,13);
        key.BorderStyle=BorderStyle.FixedSingle;key.SetBounds(2,78,432,34);key.UseSystemPasswordChar=true;prefs.Controls.Add(key);
        remember.Text="在本机加密记住";remember.SetBounds(453,76,195,32);prefs.Controls.Add(remember);
        voiceLabel=L(prefs,"",1,127,450,14);
        voiceButton=B(prefs,"导入音色配置",487,119,173,ImportVoice);
        L(prefs,"反射屏连接",1,173,160,15,true);
        wired42.Text="USB 直连";wired42.SetBounds(185,170,158,32);prefs.Controls.Add(wired42);
        boardIP.SetBounds(361,172,292,32);prefs.Controls.Add(boardIP);
        if(File.Exists(boardFile))boardIP.Text=File.ReadAllText(boardFile);
        var tip=L(prefs,"",2,208,656,13);
        wired42.CheckedChanged+=(s,e)=>{
            boardIP.Visible=boardIP.Enabled=!wired42.Checked;
            var network=(KeyButton)actions42[1];
            network.sub=wired42.Checked?"连接 Wi-Fi":"局域网模式";
            network.Text=wired42.Checked?"USB 配网":"设备网页";
            linked42=false;summary42.Text="待读取";Reset42();boardStatus.Text="先刷新待办，查看反射屏连接状态。";
            tip.Text=wired42.Checked?"USB 直连免填地址。更新密钥或音色前请先停止两端服务。":"输入反射屏 IP。双击 BOOT，在「网页入口」查看地址。";
            Devices();
        };
        boardIP.TextChanged+=(s,e)=>{linked42=false;summary42.Text="待读取";Reset42();boardStatus.Text="请刷新待办检查新地址。";Devices();};
        wired42.Checked=true;
        B(prefs,"应用并返回",485,250,175,()=>{
            if(key.Text.Length>0&&!Prepare())return;
            if(!wired42.Checked && boardIP.Text.Trim()!=""){
                try{File.WriteAllText(boardFile,boardIP.Text.Trim());}
                catch(Exception){Note("地址未保存","请检查本机设置目录。");return;}
            }
            Page("home");Note("设置已应用","启动后台后使用当前语音配置。");
        },42,true);
        L(connections,"反射屏语音网关",0,0,360,16,true);
        nets.DropDownStyle=ComboBoxStyle.DropDownList;nets.SetBounds(2,49,337,32);
        endpoint=L(connections,"",2,90,385,13);
        status=L(connections,"",2,117,654,13);
        nets.SelectedIndexChanged+=(s,e)=>{endpoint.Text="电脑 "+Selected()+" : 18080";State("网关未启动",false);};
        connections.Controls.Add(nets);
        refresh=B(connections,"刷新地址",349,40,140,Scan);
        run=B(connections,"启动网关",500,40,158,StartGateway,41,true);
        status.TextChanged+=(s,e)=>Note("语音网关",status.Text);
        ActiveControl=null;Page("home");
    }
    void BoardResult(string text){
        boardStatus.Text=text;
        linked42=text.StartsWith("已")||text.StartsWith("USB 已连接")||text.StartsWith("预置完成");
        var m=System.Text.RegularExpressions.Regex.Match(text,@"待办 (\d+) 项");
        summary42.Text=m.Success?m.Groups[1].Value+" 项":"待读取";
        if(text.StartsWith("已安排")){
            remindAt=focusSent.AddSeconds(30);
            subtitle42.Text="已安排 · 整理发布要点";
            UpdateClock42();
        }else if(!linked42 || !text.Contains("「示例任务」在列")){
            Reset42();
        }else if(remindAt==DateTime.MinValue){
            subtitle42.Text="待办 · 整理发布要点";
        }
        Note("4.2 寸反射屏",text);Devices();
    }
}
