using System;
using System.Diagnostics;
using System.IO;

internal static class RunnerIdentity {
    internal static bool IsLarp(string executable) {
        if (String.Equals(Path.GetFileName(executable), "larp.exe", StringComparison.OrdinalIgnoreCase)) return true;
        try {
            var version = FileVersionInfo.GetVersionInfo(executable);
            return String.Equals(version.OriginalFilename, "larp.exe", StringComparison.OrdinalIgnoreCase);
        } catch (IOException) { return false; }
          catch (UnauthorizedAccessException) { return false; }
    }

    internal static bool HasLarp(string directory) {
        if (File.Exists(Path.Combine(directory, "larp.exe"))) return true;
        if (!Directory.Exists(directory)) return false;
        try {
            foreach (string executable in Directory.EnumerateFiles(directory, "*.exe"))
                if (IsLarp(executable)) return true;
        } catch (IOException) {}
          catch (UnauthorizedAccessException) {}
        return false;
    }
}
