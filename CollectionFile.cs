using System.Diagnostics;
using System.Security.Cryptography;
using System.Text;

namespace ObsImageSourceConverter;

internal static class CollectionFile
{
    private const string BackupFolder = "OBS 이미지 변환기 백업";

    public static bool IsObsRunning()
    {
        foreach (string name in new[] { "obs64", "obs32", "obs" })
        {
            Process[] processes = Process.GetProcessesByName(name);
            foreach (Process process in processes)
                process.Dispose();
            if (processes.Length > 0)
                return true;
        }
        return false;
    }

    public static string BackupDirectory(string path) =>
        Path.Combine(Path.GetDirectoryName(path)!, BackupFolder, Path.GetFileName(path));

    public static string? Replace(string path, byte[] expected, byte[] replacement)
    {
        using var mutex = new Mutex(false, @"Local\OBSImageSourceConverter-" +
            System.Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(path.ToUpperInvariant()))));
        try
        {
            if (!mutex.WaitOne(0))
                throw new IOException("다른 변환기 창에서 이 파일을 저장하고 있습니다.");
        }
        catch (AbandonedMutexException)
        {
            // A previous writer exited. Recheck the file before making any change.
        }

        try
        {
            EnsureOffline();
            EnsureCurrent(path, expected);
            if (expected.AsSpan().SequenceEqual(replacement))
                return null;

            string backupDirectory = BackupDirectory(path);
            Directory.CreateDirectory(backupDirectory);
            string nonce = Guid.NewGuid().ToString("N");
            string backup = Path.Combine(backupDirectory, $"{DateTime.Now:yyyyMMdd-HHmmss-fff}-{nonce[..8]}.json");
            string temporary = Path.Combine(Path.GetDirectoryName(path)!, $".obs-image-{nonce}.tmp");
            try
            {
                using (var stream = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                {
                    stream.Write(replacement);
                    stream.Flush(flushToDisk: true);
                }
                EnsureOffline();
                EnsureCurrent(path, expected);
                File.Replace(temporary, path, backup);
                return backup;
            }
            finally
            {
                if (File.Exists(temporary))
                    File.Delete(temporary);
            }
        }
        finally
        {
            mutex.ReleaseMutex();
        }
    }

    private static void EnsureOffline()
    {
        if (IsObsRunning())
            throw new IOException("OBS를 종료한 뒤 목록을 새로고침하고 다시 시도하세요.");
    }

    private static void EnsureCurrent(string path, byte[] expected)
    {
        if (!File.ReadAllBytes(path).AsSpan().SequenceEqual(expected))
            throw new IOException("장면 모음 파일이 변경되었습니다. 목록을 새로고침한 뒤 다시 시도하세요.");
    }
}
