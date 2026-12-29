VERSION 5.00
Object = "{248DD890-BB45-11CF-9ABC-0080C7E7B78D}#1.0#0"; "MSWINSCK.OCX"
Begin VB.Form Form2
   Caption         =   "Loaded twice"
   ClientHeight    =   3000
   ClientWidth     =   4000
   Begin MSWinsockLib.Winsock wsSelf
      Left            =   120
      Top             =   120
      Protocol        =   1
      RemoteHost      =   "127.0.0.9"
      RemotePort      =   5
      LocalPort       =   7
   End
End
Attribute VB_Name = "Form2"
Option Explicit

' Every load has a new, closed control with the values of the form file.
Private Sub Form_Load()
    Debug.Print "load"; wsSelf.State; " "; wsSelf.RemoteHost; wsSelf.RemotePort; wsSelf.LocalPort
    wsSelf.LocalPort = 0
    wsSelf.Bind 0, "127.0.0.1"
    wsSelf.RemoteHost = "127.0.0.1"
    wsSelf.RemotePort = wsSelf.LocalPort
    wsSelf.SendData "self"
End Sub

' The form goes while the event of its control runs.
Private Sub wsSelf_DataArrival(ByVal bytesTotal As Long)
    Dim s As String
    wsSelf.GetData s
    Form1.Loads = Form1.Loads + 1
    Debug.Print "form 2 got "; s; Form1.Loads
    Unload Me
    If Form1.Loads < 2 Then Load Form2
End Sub
