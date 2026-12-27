Set fso = CreateObject("Scripting.FileSystemObject")
Set ws = CreateObject("WScript.Shell")
dir = fso.GetParentFolderName(WScript.ScriptFullName) & "\bin\"
ws.Run """" & dir & "tiny_widgets.exe""", 0, False
ws.Run """" & dir & "tiny_pet.exe""", 0, False
ws.Run """" & dir & "tiny_stars.exe""", 0, False
ws.Run """" & dir & "tiny_time.exe""", 0, False
ws.Run """" & dir & "tiny_cal.exe""", 0, False
ws.Run """" & dir & "tiny_viz.exe""", 0, False
ws.Run """" & dir & "tiny_metrics.exe""", 0, False
ws.Run """" & dir & "tiny_caps.exe""", 0, False
ws.Run """" & dir & "tiny_saver.exe""", 0, False
