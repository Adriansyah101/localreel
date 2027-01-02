// Stands in for Ollama on 127.0.0.1:11434 in the tests. It answers "<line>" with "T <line>".
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public class FakeOllama : IDisposable {
  readonly TcpListener listener = new TcpListener(IPAddress.Loopback, 11434);
  readonly object gate = new object();
  // The lines that were asked for, and how often the lines that contain a text still fail with this code (0: no answer at all).
  public readonly List<string> Asked = new List<string>();
  public string FailText = "";
  public int FailCount = 0, FailCode = 500, DelayMs = 0;

  // A program that the test starts would otherwise get the port too, and keep it open without an answer after the test.
  [DllImport("kernel32.dll")]
  static extern bool SetHandleInformation(IntPtr handle, uint mask, uint flags);
  static void KeepPrivate(Socket s) { SetHandleInformation(s.Handle, 1, 0); }

  public FakeOllama() {
    listener.Start();
    KeepPrivate(listener.Server);
    Thread t = new Thread(Serve);
    t.IsBackground = true;
    t.Start();
  }
  public void Dispose() { listener.Stop(); }

  void Serve() {
    try {
      for (;;)
        using (TcpClient c = listener.AcceptTcpClient()) {
          KeepPrivate(c.Client);
          try { Answer(c.GetStream()); } catch (IOException) { }
        }
    } catch (SocketException) { } catch (ObjectDisposedException) { } catch (InvalidOperationException) { }
  }

  void Answer(NetworkStream s) {
    List<byte> got = new List<byte>();
    int end = -1, want = 0;
    byte[] buf = new byte[65536];
    while (end < 0 || got.Count < end + want) {
      int n = s.Read(buf, 0, buf.Length);
      if (n <= 0) return;
      for (int i = 0; i < n; i++) got.Add(buf[i]);
      if (end >= 0) continue;
      string head = Encoding.ASCII.GetString(got.ToArray());
      end = head.IndexOf("\r\n\r\n");
      if (end < 0) continue;
      end += 4;
      int at = head.IndexOf("Content-Length: ") + 16;
      want = int.Parse(head.Substring(at, head.IndexOf('\r', at) - at));
    }
    string body = Encoding.UTF8.GetString(got.GetRange(end, want).ToArray());
    if (body == "") {
      Send(s, 200, "{\"models\":[{\"name\":\"fake:1\"}]}");
      return;
    }
    int a = body.IndexOf("explanations.\\n\\n") + 17;
    string line = body.Substring(a, body.IndexOf("\",\"stream\"") - a);
    int code = 200;
    lock (gate) {
      Asked.Add(line);
      if (FailCount > 0 && line.Contains(FailText)) { FailCount--; code = FailCode; }
    }
    if (DelayMs > 0) Thread.Sleep(DelayMs);
    if (code == 200) Send(s, 200, "{\"response\":\"T " + line + "\"}");
    else if (code != 0) Send(s, code, "{\"error\":\"made-up error\"}");
  }

  static void Send(NetworkStream s, int code, string body) {
    byte[] b = Encoding.UTF8.GetBytes("HTTP/1.0 " + code + " X\r\n\r\n" + body);
    s.Write(b, 0, b.Length);
  }
}