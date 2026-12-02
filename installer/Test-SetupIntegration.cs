// Separate console-only integration harness. Never shipped in Setup.exe.
// Compile with Framework64 csc /target:exe /platform:x64 /r:System.Windows.Forms.dll
// /r:System.IO.Compression.dll /r:System.Web.Extensions.dll Test-SetupIntegration.cs
// Run ONLY after coordinator approval:
// Test-SetupIntegration.exe --setup <final-embedded-Setup.exe> --discord <explicit-original-discord_game_sdk.dll>
// No defaults, launch invocation, shortcuts, or recursive deletion. Fixtures/logs retained.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Windows.Forms;

internal static class SetupIntegration
{
    static readonly UTF8Encoding Utf8=new UTF8Encoding(false);
    static readonly JavaScriptSerializer Json=new JavaScriptSerializer();
    static string fixture,game,mo2,token,reportPath;
    static readonly List<string> logs=new List<string>();
    static void Check(bool value,string message){if(!value)throw new Exception(message);}
    static string Hash(string path)
    {
        using(FileStream stream=File.OpenRead(path))using(SHA256 sha=SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-","").ToLowerInvariant();
    }
    static void RejectLinks(string path)
    {
        DirectoryInfo directory=new DirectoryInfo(Path.GetFullPath(path));
        while(directory!=null){if(directory.Exists)Check((directory.Attributes&FileAttributes.ReparsePoint)==0,"Redirected fixture path");directory=directory.Parent;}
    }
    static void GuardFixture()
    {
        string expected=Path.Combine(Path.GetFullPath(Path.GetTempPath()),"BlackSignalSetup-integration-"+token);
        Check(fixture==expected && Regex.IsMatch(token,"^[a-f0-9]{32}$"),"Fixture identity mismatch");
        Check(File.ReadAllText(Path.Combine(fixture,"fixture.guard"))==token,"Fixture marker mismatch");
        Check(game==Path.Combine(fixture,"Anomaly игра with spaces") && mo2==Path.Combine(fixture,"GAMMA тест with spaces"),"Root redirection blocked");
        Check(game.StartsWith(fixture+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase) && mo2.StartsWith(fixture+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase),"Live roots are never permitted");
        RejectLinks(fixture);RejectLinks(game);RejectLinks(mo2);
    }
    static Dictionary<string,string> Snapshot(string root)
    {
        Dictionary<string,string> result=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        foreach(string path in Directory.GetFiles(root,"*",SearchOption.AllDirectories))
        {Check((File.GetAttributes(path)&FileAttributes.ReparsePoint)==0,"Unexpected file link");result.Add(path,Hash(path));}
        return result;
    }
    static void SameSnapshot(Dictionary<string,string> expected,string root)
    {
        Dictionary<string,string> actual=Snapshot(root);Check(expected.Count==actual.Count,"Unexpected file creation/removal");
        foreach(KeyValuePair<string,string> pair in expected)Check(actual.ContainsKey(pair.Key)&&actual[pair.Key]==pair.Value,"Changed file: "+pair.Key);
    }
    static string InvokeBackend(Form form,MethodInfo method,FieldInfo logField)
    {
        GuardFixture(); // Immediately before EVERY backend invocation, never default roots.
        try{return (string)method.Invoke(form,new object[]{mo2,game,false});}
        finally
        {
            Application.DoEvents();
            object path=logField.GetValue(form);if(path!=null)logs.Add(path.ToString());
        }
    }
    static void Write(string path,string value){Directory.CreateDirectory(Path.GetDirectoryName(path));File.WriteAllText(path,value,Utf8);}
    static void Report(string status,string error)
    {
        if(reportPath!=null)File.WriteAllText(reportPath,Json.Serialize(new {status=status,error=error,fixture=fixture,backend_logs=logs,game_launched=false,shortcuts_requested=false}),Utf8);
    }
    [STAThread] static int Main(string[] args)
    {
        try
        {
            Check(args.Length==4 && args[0]=="--setup" && args[2]=="--discord","Required: --setup <final.exe> --discord <explicit-source.dll>; no live defaults");
            string setup=Path.GetFullPath(args[1]),discord=Path.GetFullPath(args[3]);
            Check(File.Exists(setup)&&File.Exists(discord),"Explicit inputs missing");
            Assembly assembly=Assembly.LoadFrom(setup);
            using(Stream input=assembly.GetManifestResourceStream("BlackSignal.Payload.zip"))
            {
                Check(input!=null,"No embedded payload");
                using(ZipArchive zip=new ZipArchive(input,ZipArchiveMode.Read))
                {
                    ZipArchiveEntry entry=zip.GetEntry("package.json");Check(entry!=null,"No package manifest");
                    Dictionary<string,object> manifest;
                    using(StreamReader reader=new StreamReader(entry.Open(),Encoding.UTF8))manifest=Json.Deserialize<Dictionary<string,object>>(reader.ReadToEnd());
                    Check(manifest.ContainsKey("external_files"),"Fixture expects explicit external Discord metadata");
                    string expected=null;
                    foreach(object value in (IEnumerable)manifest["external_files"])
                    {
                        Dictionary<string,object> item=(Dictionary<string,object>)value;
                        if((string)item["name"]=="discord_game_sdk.dll")expected=((string)item["sha256"]).ToLowerInvariant();
                    }
                    Check(expected!=null && Hash(discord)==expected,"Provided Discord source does not match embedded manifest");
                }
            }
            token=Guid.NewGuid().ToString("N");fixture=Path.Combine(Path.GetFullPath(Path.GetTempPath()),"BlackSignalSetup-integration-"+token);
            Check(!Directory.Exists(fixture),"Fixture exists");RejectLinks(fixture);Directory.CreateDirectory(fixture);
            Write(Path.Combine(fixture,"fixture.guard"),token);reportPath=Path.Combine(fixture,"integration-result.json");
            game=Path.Combine(fixture,"Anomaly игра with spaces");mo2=Path.Combine(fixture,"GAMMA тест with spaces");
            Directory.CreateDirectory(game);Directory.CreateDirectory(mo2);Directory.CreateDirectory(Path.Combine(game,"db"));
            Write(Path.Combine(game,"AnomalyLauncher.exe"),"FAKE ORIGINAL LAUNCHER - NEVER EXECUTE");
            Write(Path.Combine(game,"bin","AnomalyDX11AVX.exe"),"FAKE ORIGINAL ENGINE - NEVER EXECUTE");
            File.Copy(discord,Path.Combine(game,"bin","discord_game_sdk.dll"));
            Write(Path.Combine(game,"appdata","user.ltx"),"original-config\r\n");
            Write(Path.Combine(game,"appdata","savedgames","original.scop"),"original-save");
            Write(Path.Combine(game,"fsgame.ltx"),"$app_data_root$ = true | false | "+Path.Combine(game,"appdata")+"\\\r\n$game_data$ = false | true | $fs_root$ | gamedata\\\r\n");
            Write(Path.Combine(mo2,"ModOrganizer.exe"),"FAKE MO2 - NEVER EXECUTE");
            Write(Path.Combine(mo2,"ModOrganizer.ini"),"[General]\r\nselected_profile=@ByteArray(G.A.M.M.A)\r\ngamePath=@ByteArray("+game.Replace("\\","\\\\")+")\r\n");
            Write(Path.Combine(mo2,"profiles","G.A.M.M.A","modlist.txt"),"# fixture\r\n-Black Signal Engine QA - TEST ONLY\r\n");
            GuardFixture();
            Dictionary<string,string> original=Snapshot(fixture);
            string desktop=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),"Black Signal Engine.lnk");
            string shortcutBefore=File.Exists(desktop)?Hash(desktop):null;
            Type type=assembly.GetType("BlackSignalSetup.SetupForm",true);
            MethodInfo method=type.GetMethod("RunBackend",BindingFlags.NonPublic|BindingFlags.Instance);
            FieldInfo logField=type.GetField("logPath",BindingFlags.NonPublic|BindingFlags.Instance);
            Check(method!=null && method.GetParameters().Length==3 && logField!=null,"GUI integration contract missing");
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            using(Form form=(Form)Activator.CreateInstance(type,BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance,null,new object[]{false},null))
            {
                IntPtr handle=form.Handle;Check(handle!=IntPtr.Zero,"Hidden form handle missing");
                string expectedLauncher=Path.Combine(game,"bin-blacksignal","Launch-BlackSignal.cmd");
                Check(InvokeBackend(form,method,logField)==expectedLauncher,"Fresh install not verified by GUI");
                foreach(KeyValuePair<string,string> item in original)Check(Hash(item.Key)==item.Value,"Original changed: "+item.Key);
                string data=Path.Combine(mo2,"BlackSignalEngine-data");
                Write(Path.Combine(data,"savedgames","new-private-save.scop"),"new-user-save");
                Write(Path.Combine(data,"user.ltx"),"user-custom-config");
                Dictionary<string,string> privateData=Snapshot(data);
                Check(InvokeBackend(form,method,logField)==expectedLauncher,"Second install not verified by GUI");
                SameSnapshot(privateData,data);
                foreach(KeyValuePair<string,string> item in original)Check(Hash(item.Key)==item.Value,"Original changed on refresh: "+item.Key);
                // Simulate a managed older release in this GUID fixture, then exercise GUI Auto update.
                GuardFixture();
                string binaryDir=Path.Combine(game,"bin-blacksignal");
                foreach(string file in new[]{"package.json","install-state.json"})
                {
                    string path=Path.Combine(binaryDir,file);
                    Dictionary<string,object> metadata=Json.Deserialize<Dictionary<string,object>>(File.ReadAllText(path));
                    metadata["version"]="older-fixture-release";Write(path,Json.Serialize(metadata));
                }
                string originalBackup=Hash(Path.Combine(binaryDir,"backup","modlist.original.txt"));
                Check(InvokeBackend(form,method,logField)==expectedLauncher,"GUI automatic update not verified");
                Check(File.Exists(Path.Combine(binaryDir,"update-transaction.json")),"Update journal missing");
                SameSnapshot(privateData,data);
                Check(Hash(Path.Combine(binaryDir,"backup","modlist.original.txt"))==originalBackup,"Original profile backup changed");
                Write(Path.Combine(data,"savedgames","after-update.scop"),"progress-after-update");
                privateData=Snapshot(data);
                FieldInfo rollbackField=type.GetField("rollbackOperation",BindingFlags.NonPublic|BindingFlags.Instance);
                Check(rollbackField!=null,"GUI rollback operation missing");
                rollbackField.SetValue(form,true);
                try{Check(InvokeBackend(form,method,logField)==expectedLauncher,"GUI binary rollback not verified");}
                finally{rollbackField.SetValue(form,false);}
                SameSnapshot(privateData,data);
                Dictionary<string,object> restored=Json.Deserialize<Dictionary<string,object>>(File.ReadAllText(Path.Combine(binaryDir,"install-state.json")));
                Check((string)restored["version"]=="older-fixture-release","Rollback did not restore previous version");
                // Corrupt ONLY the fixture's installed engine, then prove rejection precedes all changes.
                string engine=Path.Combine(game,"bin-blacksignal","BlackSignalDX11AVX.exe");
                GuardFixture();File.AppendAllText(engine,"fixture-corruption",Utf8);
                Dictionary<string,string> beforeFailure=Snapshot(fixture);
                bool rejected=false;
                try{InvokeBackend(form,method,logField);}catch(TargetInvocationException ex){rejected=ex.InnerException is IOException;}
                Check(rejected,"Corrupted installed binary was not rejected");SameSnapshot(beforeFailure,fixture);
            }
            Check((File.Exists(desktop)?Hash(desktop):null)==shortcutBefore,"Desktop shortcut changed despite false option");
            Report("PASS",null);Console.WriteLine("PASS: fresh GUI/backend install, preserved private data on refresh, corrupt-binary prewrite rejection. Fixture retained: "+fixture);return 0;
        }
        catch(Exception ex){Report("FAIL",ex.ToString());Console.Error.WriteLine(ex);if(fixture!=null)Console.Error.WriteLine("Fixture retained: "+fixture);return 1;}
    }
}
