// RevlineLink is launched only for online play. It owns an offscreen WebView2
// and communicates with the parent over inherited anonymous pipes.
using System;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

sealed class Bridge : ApplicationContext {
    readonly Form owner = new Form { ShowInTaskbar = false };
    readonly WebView2 view = new WebView2();
    bool started;
    static string Script(string name) {
        using (var reader = new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream(name)))
            return reader.ReadToEnd();
    }

    // Bounded synchronous dispatch from worker to UI gives back pressure
    // without accumulating network frames in the Windows message queue.
    void ReadCommands() {
        try {
            string line;
            while ((line = Console.ReadLine()) != null) {
                if (line.Length > 2820) break;
                owner.Invoke(new Action<string>(cmd => {
                    if (started) view.CoreWebView2.PostWebMessageAsString(cmd);
                }), line);
            }
        } catch (Exception) { }
        // Let already-dispatched messages reach the data channel before disposing.
        Thread.Sleep(110);
        try { owner.BeginInvoke(new Action(ExitThread)); } catch (Exception) { }
        Thread.Sleep(2000);
        Environment.Exit(0);
    }

    public Bridge(string role, string code) {
        owner.Controls.Add(view);
        var handle = owner.Handle;
        var child = view.Handle;
        owner.BeginInvoke(new Action(() => Start(role, code)));
        new Thread(ReadCommands) { IsBackground=true }.Start();
    }

    async void Start(string role, string code) {
        try {
            var data = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                   "Revline", "WebRTC");
            var env = await CoreWebView2Environment.CreateAsync(null, data);
            await view.EnsureCoreWebView2Async(env);
            var core = view.CoreWebView2;
            core.Settings.AreDevToolsEnabled = false;
            core.Settings.AreHostObjectsAllowed = false;
            core.Settings.AreDefaultScriptDialogsEnabled = false;
            core.Settings.IsStatusBarEnabled = false;
            core.NewWindowRequested += (s,e) => e.Handled = true;
            core.PermissionRequested += (s,e) => e.State = CoreWebView2PermissionState.Deny;
            bool initial = true;
            core.NavigationStarting += (s,e) => { e.Cancel = !initial; initial = false; };
            core.ProcessFailed += (s,e) => { Console.WriteLine("=!Online service stopped"); ExitThread(); };
            core.WebMessageReceived += (s,e) => {
                try {
                    string line = e.TryGetWebMessageAsString();
                    if (line.Length < 2820 && !line.Contains("\n") && !line.Contains("\r"))
                        Console.WriteLine(line);
                } catch (Exception) { ExitThread(); }
            };
            // Internal QA may substitute a local PeerServer, never an arbitrary URL.
            ushort port;
            if (!ushort.TryParse(Environment.GetEnvironmentVariable("REVLINE_RTC_TEST_PORT"),out port)) port=0;
            string script = Script("peer.js") + "\n;" + Script("bridge.js") +
                "\n;driveLink(" + (role == "host" ? "true" : "false") + ",'" + code + "'," + port + ");";
            core.NavigationCompleted += async (s,e) => {
                try {
                    if (!e.IsSuccess) throw new Exception();
                    await core.ExecuteScriptAsync(script);
                    started=true;

                } catch (Exception) { Console.WriteLine("=!WebRTC startup failed"); ExitThread(); }
            };
            core.NavigateToString("<!doctype html><title>Revline</title>");
        } catch (Exception) { Console.WriteLine("=!Check WebView2 Runtime"); ExitThread(); }
    }
    protected override void Dispose(bool disposing) {
        if (disposing) owner.Dispose();
        base.Dispose(disposing);
    }
    [STAThread] static int Main(string[] args) {
        if (!Console.IsInputRedirected || !Console.IsOutputRedirected || args.Length != 2 ||
            (args[0] != "host" && args[0] != "join") || !Regex.IsMatch(args[1], @"\A[A-Z0-9_-]{1,48}\z"))
            return 2;
        Application.SetUnhandledExceptionMode(UnhandledExceptionMode.ThrowException);
        try { using (var app = new Bridge(args[0],args[1])) Application.Run(app); }
        catch(Exception) { Console.WriteLine("=!Check WebView2 Runtime"); return 3; }
        return 0;
    }
}


