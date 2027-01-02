// Stands in for ffmpeg.exe, nvidia-smi.exe and whisper-cli.exe in the tests. What it does depends on words in the made-up video:
// BROKEN never gives a picture, PARTLY only with the simple second command, SLOW takes half a second, HANG does not end.
// A file fake.txt next to it can hold lines "name number": audio (ms for one sound track), load and track (ms of Whisper for the
// model and for each file), stopAfter (Whisper fails after so many files), drop (Whisper does not find the file with this number).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

static class FakeTool {
  static int Setting(string self, string name) {
    string file = Path.Combine(Path.GetDirectoryName(self), "fake.txt");
    if (File.Exists(file))
      foreach (string line in File.ReadAllLines(file))
        if (line.StartsWith(name + " ")) return int.Parse(line.Substring(name.Length + 1));
    return 0;
  }

  // Two seconds of sound: a WAV header and the text of the video, so that Whisper knows which one it is.
  static int WriteSound(string self, string video, string wav) {
    string text = File.ReadAllText(video);
    Thread.Sleep(Setting(self, "audio"));
    if (text.Contains("SILENT")) {
      Console.Error.WriteLine("Stream map '0:a:0' matches no streams.");
      return 1;
    }
    byte[] data = new byte[64000], said = Encoding.UTF8.GetBytes(text.Substring(0, Math.Min(text.Length, 200)) + "\n");
    Array.Copy(said, data, said.Length);
    using (BinaryWriter w = new BinaryWriter(File.Create(wav))) {
      w.Write(Encoding.ASCII.GetBytes("RIFF"));
      w.Write(36 + data.Length);
      w.Write(Encoding.ASCII.GetBytes("WAVEfmt "));
      w.Write(16);
      w.Write((short)1);
      w.Write((short)1);
      w.Write(16000);
      w.Write(32000);
      w.Write((short)2);
      w.Write((short)16);
      w.Write(Encoding.ASCII.GetBytes("data"));
      w.Write(data.Length);
      w.Write(data);
    }
    return 0;
  }

  // Like the real one it skips a missing file and then pairs the rest with the names of the results by position.
  static int Whisper(string self, string[] args) {
    List<string> files = new List<string>(), results = new List<string>();
    for (int i = 0; i + 1 < args.Length; i++) {
      if (args[i] == "-f" && File.Exists(args[i + 1])) files.Add(args[i + 1]);
      if (args[i] == "-of") results.Add(args[i + 1]);
    }
    if (results.Count == 0) return 0;
    int drop = Setting(self, "drop");
    if (drop > 0 && files.Count > 1) files.RemoveAt(drop - 1);
    bool translate = Array.IndexOf(args, "-tr") >= 0;
    string log = Path.Combine(Path.GetDirectoryName(self), "fake-whisper.log");
    File.AppendAllText(log, (translate ? "translate " : "transcribe ") + files.Count + "\n");
    Thread.Sleep(Setting(self, "load"));
    int stop = Setting(self, "stopAfter");
    for (int i = 0; i < files.Count; i++) {
      if (stop > 0 && i == stop && files.Count > 1) return 3;
      Console.Error.WriteLine("main: processing '" + files[i] + "' (32000 samples, 2.0 sec)");
      string said = Encoding.UTF8.GetString(File.ReadAllBytes(files[i]), 44, 200).Split('\n')[0].Split(' ')[2];
      Thread.Sleep(Setting(self, "track"));
      StringBuilder vtt = new StringBuilder("WEBVTT\n\n");
      string[] words = { "first", "second", "third" };
      for (int k = 0; k < words.Length; k++)
        vtt.Append("00:00:00." + k * 3 + "00 --> 00:00:00." + (k * 3 + 2) + "00\nSentence " + words[k] + " of " + said + (translate ? " in English" : "") + ".\n\n");
      File.WriteAllText(results[i] + ".vtt", vtt.ToString());
    }
    return 0;
  }

  static int Main(string[] args) {
    string self = Process.GetCurrentProcess().MainModule.FileName, logs = Path.Combine(Path.GetDirectoryName(self), "fake-log");
    string name = Path.GetFileName(self);
    if (name.StartsWith("nvidia-smi")) {
      // What it prints is in the file next to it.
      string answer = File.ReadAllText(Path.ChangeExtension(self, ".txt"));
      Console.Out.Write(answer);
      Console.Out.Flush();
      if (answer.Contains("HANG")) Thread.Sleep(60000);
      return 0;
    }
    if (name.StartsWith("whisper-cli")) return Whisper(self, args);
    if (!name.StartsWith("ffmpeg")) return 1;
    List<string> inputs = new List<string>(), seeks = new List<string>();
    for (int i = 0; i + 1 < args.Length; i++) {
      if (args[i] == "-i") inputs.Add(args[i + 1]);
      if (args[i] == "-ss") seeks.Add(args[i + 1]);
    }
    string output = args[args.Length - 1], video = inputs[0];
    if (output.EndsWith(".wav")) return WriteSound(self, video, output);
    string text = File.ReadAllText(video);
    bool sprite = output.EndsWith(".part"), broken = text.Contains("BROKEN");
    long start = DateTime.UtcNow.Ticks;
    if (text.Contains("HANG")) Thread.Sleep(60000);
    if (sprite && text.Contains("SLOW")) Thread.Sleep(500);
    int code = 0;
    if (output == "-" && !broken) {
      for (int i = 0; i < seeks.Count; i++) {
        Console.Error.WriteLine("[Parsed_metadata_3 @ 0x" + i + "] frame:0 pts:0 pts_time:" + seeks[i]);
        Console.Error.WriteLine("[Parsed_metadata_3 @ 0x" + i + "] lavfi.signalstats.YAVG=100");
      }
    } else if (sprite) {
      bool simple = Array.IndexOf(args, "-vf") >= 0;
      if (broken || (text.Contains("PARTLY") && !simple)) code = 1;
      else {
        byte[] hash = SHA256.Create().ComputeHash(Encoding.UTF8.GetBytes(text + string.Join(" ", seeks.ToArray())));
        File.WriteAllText(output, "RIFF0000WEBP" + BitConverter.ToString(hash) + BitConverter.ToString(hash));
      }
    } else if (output != "-" && !broken) {
      Console.Error.WriteLine("  Duration: 00:00:20.00, start: 0.000000, bitrate: 1 kb/s");
    }
    if (Directory.Exists(logs))
      File.WriteAllText(Path.Combine(logs, Guid.NewGuid() + ".txt"), start + "|" + DateTime.UtcNow.Ticks + "|" + (sprite ? "sprite" : "other") + "|" + video);
    return code;
  }
}
