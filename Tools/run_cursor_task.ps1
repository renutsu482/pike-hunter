# Sends a task to Cursor from the terminal (Cursor CLI, `agent`) and writes a LIVE, human readable log
# (assistant messages + tool calls as they happen) so Recep can watch it in Cursor / any editor.
# Usage:  powershell -File Tools\run_cursor_task.ps1 [-Prompt "..."] [-Log PikeHunter\Saved\cursor_live.log] [-Mode ask|plan]
# Default prompt: apply docs/NEXT_TASK.md. Needs `agent login` done once. Editor must be closed if the task builds.
param(
    [string]$Prompt = "docs/NEXT_TASK.md dosyasını oku ve uygula (AGENTS.md kurallarına uy). Bitince sonucu 5 satırda özetle.",
    [string]$Log = "PikeHunter\Saved\cursor_live.log",
    [ValidateSet("", "ask", "plan")][string]$Mode = "",
    [string]$Task = ""          # short plain-language description of the job, shown at the top of the log ("NOW: ...")
)

$repo = Split-Path -Parent $PSScriptRoot
$logFull = Join-Path $repo $Log
$env:Path = [Environment]::GetEnvironmentVariable("Path", "User") + ";" + [Environment]::GetEnvironmentVariable("Path", "Machine")
$header = @()
if ($Task) { $header += ("[{0}] NOW: {1}" -f (Get-Date -Format "HH:mm:ss"), $Task) }
$header += ("[{0}] PROMPT: {1}" -f (Get-Date -Format "HH:mm:ss"), $Prompt)
Set-Content -Path $logFull -Value $header -Encoding utf8

function Write-Live($text) { Add-Content -Path $logFull -Value ("[{0}] {1}" -f (Get-Date -Format "HH:mm:ss"), $text) -Encoding utf8 }

$args = @("-p", "--trust", "--workspace", $repo, "--output-format", "stream-json")
if ($Mode -eq "") { $args += "--force" } else { $args += @("--mode", $Mode) }
$args += $Prompt

Set-Location $repo
& agent @args 2>&1 | ForEach-Object {
    $line = "$_"
    try { $e = $line | ConvertFrom-Json -ErrorAction Stop } catch { Write-Live $line; return }
    switch ($e.type) {
        "assistant" {
            if (-not $e.model_call_id) { return }     # skip per-token deltas, keep the full message
            foreach ($c in $e.message.content) { if ($c.type -eq "text" -and $c.text.Trim()) { Write-Live ("CURSOR: " + $c.text.Trim()) } }
        }
        "tool_call" {
            $name = ($e.tool_call.PSObject.Properties | Select-Object -First 1).Name
            $a = $e.tool_call.$name.args
            $detail = if ($a.command) { $a.command } elseif ($a.path) { $a.path } elseif ($a.pattern) { $a.pattern } else { "" }
            if ($e.subtype -eq "started") { Write-Live ("  > {0}: {1}" -f ($name -replace "ToolCall$", ""), $detail) }
            elseif ($e.subtype -eq "completed") {
                $r = $e.tool_call.$name.result
                $ok = if ($r.error -or $r.failure -or $r.rejected) { "FAILED" } else { "ok" }
                Write-Live ("  < {0}: {1}" -f ($name -replace "ToolCall$", ""), $ok)
            }
        }
        "result" { Write-Live ("DONE: " + $e.subtype + " " + $e.result) }
    }
}
Write-Live "FINISHED (exit $LASTEXITCODE)"
