# Locate the real PaperEngine icon in the Windows 11 notification overflow.
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class EventTrayTest {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls,string title);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags,uint x,uint y,uint data,UIntPtr extra);
}
'@
$ae = [Windows.Automation.AutomationElement]
$scope = [Windows.Automation.TreeScope]
$tray = [EventTrayTest]::FindWindowW('Shell_TrayWnd',$null)
if ($tray -eq [IntPtr]::Zero) { return }
$root = $ae::FromHandle($tray)
$condition = [Windows.Automation.PropertyCondition]::new($ae::AutomationIdProperty,'SystemTrayIcon')
$chevron = $root.FindAll($scope::Descendants,$condition) | Where-Object {
    $_.Current.Name -match 'Show Hidden Icons|Ausgeblendete Symbole' -and !$_.Current.IsOffscreen
} | Select-Object -First 1
if (!$chevron) { return }
$r = $chevron.Current.BoundingRectangle
[void][EventTrayTest]::SetCursorPos([int]($r.X+$r.Width/2),[int]($r.Y+$r.Height/2))
[EventTrayTest]::mouse_event(2,0,0,0,[UIntPtr]::Zero)
[EventTrayTest]::mouse_event(4,0,0,0,[UIntPtr]::Zero)
Start-Sleep -Milliseconds 500
$condition = [Windows.Automation.PropertyCondition]::new(
    $ae::ClassNameProperty,'TopLevelWindowForOverflowXamlIsland')
$overflow = $ae::RootElement.FindFirst($scope::Children,$condition)
if (!$overflow) { return }
$condition = [Windows.Automation.PropertyCondition]::new($ae::AutomationIdProperty,'NotifyItemIcon')
$entry = $overflow.FindAll($scope::Descendants,$condition) | Where-Object {
    $_.Current.Name -like 'PaperEngine*' -and !$_.Current.IsOffscreen
} | Select-Object -First 1
if (!$entry) { return }
$r = $entry.Current.BoundingRectangle
"$([int]($r.X+$r.Width/2)) $([int]($r.Y+$r.Height/2))"
