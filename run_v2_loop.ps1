[CmdletBinding()]
param(
    [string]$RepoRoot = (Get-Location).Path,
    [string]$ExpectedRemote = "https://github.com/popolana/polanaearthv2",
    [ValidateSet("auto-edit", "auto", "yolo")]
    [string]$ApprovalMode = "yolo",
    [int]$MaxSteps = 40,
    [int]$MaxRetries = 2,
    [int]$MaxSessionTurns = 45,
    [string]$MaxWallTime = "25m",
    [int]$MaxToolCalls = 120,
    [string[]]$ExtraReadDirs = @(),
    [switch]$ForceResearch,
    [switch]$SkipAudit,
    [switch]$SingleStep,
    [switch]$AutoApproveCheckpoints,
    [switch]$QuietStream
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$script:Utf8NoBom = New-Object System.Text.UTF8Encoding($false)
$script:BinaryExts = @(
    ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".tif", ".tiff", ".ico",
    ".f32", ".plc1", ".plb1", ".pvl1", ".zip", ".7z", ".exe", ".dll",
    ".lib", ".obj", ".pdb", ".ilk", ".exp", ".bin", ".ttf", ".otf", ".wasm"
)

function Write-Utf8NoBomFile {
    param([string]$Path, [string]$Text)
    $dir = [System.IO.Path]::GetDirectoryName($Path)
    if ($dir -and -not (Test-Path $dir)) {
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
    }
    [System.IO.File]::WriteAllText($Path, $Text, $script:Utf8NoBom)
}

function Has-Prop {
    param([object]$Obj, [string]$Name)
    if ($null -eq $Obj) { return $false }
    return (@($Obj.PSObject.Properties.Name) -contains $Name)
}

function Test-IgnoredPath {
    param([string]$RelPath)
    $n = ($RelPath -replace "\\", "/").Trim().ToLowerInvariant()
    foreach ($prefix in @("data/", "build/", ".loop/", "logs/", "runs/")) {
        if ($n.StartsWith($prefix)) {
            return $true
        }
    }
    return $false
}

function Test-IsTestExeName {
    param([string]$Name)
    $n = $Name.ToLowerInvariant()
    return ($n -like "*tests*" -or $n -like "*_test*" -or $n -like "test_*")
}

function Normalize-RemoteUrl {
    param([string]$Url)
    $u = $Url.Trim().TrimEnd("/")
    if ($u.EndsWith(".git")) {
        $u = $u.Substring(0, $u.Length - 4)
    }
    return $u.ToLowerInvariant()
}

function Invoke-Native {
    param(
        [string]$Exe,
        [string[]]$ArgList,
        [switch]$AllowFailure,
        [switch]$Echo
    )
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        $raw = & $Exe @ArgList 2>&1
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $prevEap
    }
    $lines = New-Object System.Collections.Generic.List[string]
    if ($null -ne $raw) {
        foreach ($item in $raw) {
            $s = $item.ToString()
            $lines.Add($s)
            if ($Echo) {
                Write-Host $s
            }
        }
    }
    $text = ($lines -join "`n")
    if (-not $AllowFailure -and $code -ne 0) {
        throw "Command failed (exit $code): $Exe $($ArgList -join ' ')`n$text"
    }
    return [PSCustomObject]@{
        ExitCode = $code
        Text     = $text
    }
}

function Invoke-QwenStream {
    param(
        [string]$StageLabel,
        [string[]]$ArgList,
        [string]$LogPath
    )
    $logLines = New-Object System.Collections.Generic.List[string]
    $inThinking = $false
    $inText = $false

    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & qwen @ArgList 2>&1 | ForEach-Object {
            $line = $_.ToString()
            $logLines.Add($line)
            if ($QuietStream) { return }
            $trimmed = $line.Trim()
            if ($trimmed.Length -eq 0) { return }
            if (-not $trimmed.StartsWith("{")) {
                if ($inThinking -or $inText) {
                    Write-Host ""
                    $inThinking = $false
                    $inText = $false
                }
                Write-Host "[$StageLabel] $trimmed"
                return
            }
            $ev = $null
            try {
                $ev = $trimmed | ConvertFrom-Json
            } catch {
                return
            }
            $evType = if (Has-Prop $ev "type") { $ev.type.ToString() } else { "" }

            # Partial streaming deltas (OpenAI/Anthropic-style stream-json)
            if ($evType -eq "content_block_delta" -and (Has-Prop $ev "delta")) {
                $d = $ev.delta
                $dt = if (Has-Prop $d "type") { $d.type.ToString() } else { "" }
                if ($dt -eq "thinking_delta" -and (Has-Prop $d "thinking")) {
                    if (-not $inThinking) {
                        if ($inText) { Write-Host ""; $inText = $false }
                        Write-Host -NoNewline "[$StageLabel][think] " -ForegroundColor DarkCyan
                        $inThinking = $true
                    }
                    Write-Host -NoNewline $d.thinking -ForegroundColor DarkCyan
                } elseif ($dt -eq "text_delta" -and (Has-Prop $d "text")) {
                    if (-not $inText) {
                        if ($inThinking) { Write-Host ""; $inThinking = $false }
                        Write-Host -NoNewline "[$StageLabel] "
                        $inText = $true
                    }
                    Write-Host -NoNewline $d.text
                }
                return
            }

            if ($evType -eq "content_block_start" -and (Has-Prop $ev "content_block")) {
                $cb = $ev.content_block
                $ct = if (Has-Prop $cb "type") { $cb.type.ToString() } else { "" }
                if ($ct -eq "tool_use") {
                    if ($inThinking -or $inText) {
                        Write-Host ""
                        $inThinking = $false
                        $inText = $false
                    }
                    $tname = if (Has-Prop $cb "name") { $cb.name.ToString() } else { "tool" }
                    Write-Host "[$StageLabel][tool] $tname" -ForegroundColor DarkYellow
                }
                return
            }

            if ($evType -eq "content_block_stop" -or $evType -eq "message_stop") {
                if ($inThinking -or $inText) {
                    Write-Host ""
                    $inThinking = $false
                    $inText = $false
                }
                return
            }

            # Fallback for non-delta assistant/reasoning events
            if ($evType -eq "assistant" -and (Has-Prop $ev "message") -and (Has-Prop $ev.message "content")) {
                if ($inThinking -or $inText) {
                    Write-Host ""
                    $inThinking = $false
                    $inText = $false
                }
                foreach ($part in @($ev.message.content)) {
                    $pt = if (Has-Prop $part "type") { $part.type.ToString() } else { "" }
                    if ($pt -eq "thinking" -and (Has-Prop $part "thinking")) {
                        Write-Host "[$StageLabel][think] $($part.thinking)" -ForegroundColor DarkCyan
                    } elseif ($pt -eq "tool_use" -and (Has-Prop $part "name")) {
                        Write-Host "[$StageLabel][tool] $($part.name)" -ForegroundColor DarkYellow
                    }
                }
                return
            }

            if ($evType -eq "result") {
                if ($inThinking -or $inText) {
                    Write-Host ""
                    $inThinking = $false
                    $inText = $false
                }
                $sub = if (Has-Prop $ev "subtype") { $ev.subtype.ToString() } else { "done" }
                Write-Host "[$StageLabel][done] $sub" -ForegroundColor Green
            }
        }
        $code = $LASTEXITCODE
    } finally {
        if ($inThinking -or $inText) {
            Write-Host ""
        }
        $ErrorActionPreference = $prevEap
    }

    $fullText = ($logLines -join "`n")
    Write-Utf8NoBomFile -Path $LogPath -Text ($fullText + "`n")
    return [PSCustomObject]@{
        ExitCode = $code
        Text     = $fullText
    }
}

function Assert-Prerequisites {
    param([string]$ExpectedNorm)
    foreach ($tool in @("qwen", "git", "gh", "cmake", "ctest")) {
        $found = Get-Command $tool -ErrorAction SilentlyContinue
        if (-not $found) {
            throw "Required tool not found on PATH: $tool"
        }
    }
    if (-not (Test-Path (Join-Path $RepoRoot ".git"))) {
        throw "RepoRoot is not a git repository: $RepoRoot"
    }
    $remoteRes = Invoke-Native -Exe "git" -ArgList @("remote", "get-url", "origin")
    $actualNorm = Normalize-RemoteUrl $remoteRes.Text
    if ($actualNorm -ne $ExpectedNorm) {
        throw "Origin remote mismatch. Expected '$ExpectedNorm', got '$actualNorm'."
    }
    $authRes = Invoke-Native -Exe "gh" -ArgList @("auth", "status") -AllowFailure
    if ($authRes.ExitCode -ne 0) {
        throw "GitHub CLI is not authenticated. Run 'gh auth login' before starting the loop.`n$($authRes.Text)"
    }
    $branchRes = Invoke-Native -Exe "git" -ArgList @("branch", "--show-current")
    if ($branchRes.Text.Trim() -ne "main") {
        throw "Expected to be on branch 'main', got '$($branchRes.Text.Trim())'."
    }
    $headCheck = Invoke-Native -Exe "git" -ArgList @("rev-parse", "--verify", "HEAD") -AllowFailure
    if ($headCheck.ExitCode -ne 0) {
        throw "Repository has no commits yet. Make the initial commit first."
    }
}

function Get-RepoFiles {
    $listRes = Invoke-Native -Exe "git" -ArgList @("ls-files", "--cached", "--others", "--exclude-standard")
    $items = New-Object System.Collections.Generic.List[string]
    foreach ($relRaw in ($listRes.Text -split "`n")) {
        $rel = $relRaw.Trim()
        if ($rel.Length -eq 0) { continue }
        if (Test-IgnoredPath $rel) { continue }
        $items.Add($rel)
    }
    return @($items | Sort-Object -Unique)
}

function Get-TreeFingerprint {
    $lines = New-Object System.Collections.Generic.List[string]
    $files = @(Get-RepoFiles)
    foreach ($rel in $files) {
        $full = Join-Path $RepoRoot ($rel -replace "/", "\")
        if (Test-Path -LiteralPath $full -PathType Leaf) {
            $h = (Get-FileHash -Algorithm SHA256 -LiteralPath $full).Hash.ToLowerInvariant()
            $lines.Add("$rel=$h")
        } else {
            $lines.Add("$rel=MISSING")
        }
    }
    $joined = $lines -join "`n"
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $hashBytes = $sha.ComputeHash($script:Utf8NoBom.GetBytes($joined))
    } finally {
        $sha.Dispose()
    }
    return ([System.BitConverter]::ToString($hashBytes) -replace "-", "").ToLowerInvariant()
}

function Test-AsciiNoBom {
    $errors = New-Object System.Collections.Generic.List[string]
    $files = @(Get-RepoFiles)
    foreach ($rel in $files) {
        $ext = [System.IO.Path]::GetExtension($rel).ToLowerInvariant()
        if ($script:BinaryExts -contains $ext) {
            continue
        }
        $full = Join-Path $RepoRoot ($rel -replace "/", "\")
        if (-not (Test-Path -LiteralPath $full -PathType Leaf)) {
            continue
        }
        $bytes = [System.IO.File]::ReadAllBytes($full)
        if ($bytes.Length -eq 0) {
            continue
        }
        if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
            $errors.Add("UTF-8 BOM detected: $rel")
            continue
        }
        if ($bytes.Length -ge 2 -and (($bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) -or ($bytes[0] -eq 0xFE -and $bytes[1] -eq 0xFF))) {
            $errors.Add("UTF-16 BOM detected: $rel")
            continue
        }
        for ($i = 0; $i -lt $bytes.Length; $i++) {
            $b = $bytes[$i]
            if ($b -gt 0x7F) {
                $errors.Add("Non-ASCII byte 0x$($b.ToString('X2')) at offset $i in $rel")
                break
            }
            if ($b -lt 0x20 -and $b -ne 0x09 -and $b -ne 0x0A -and $b -ne 0x0D) {
                $errors.Add("Control byte 0x$($b.ToString('X2')) at offset $i in $rel")
                break
            }
        }
    }
    return $errors.ToArray()
}

function Invoke-BuildAndTestGate {
    param([string]$LogDir, [string]$TagSafe)
    $cmakeFile = Join-Path $RepoRoot "CMakeLists.txt"
    $summaryPath = Join-Path $LogDir "${TagSafe}_build_test_summary.log"
    if (-not (Test-Path $cmakeFile)) {
        $msg = "No CMakeLists.txt yet (doc-only gate)."
        Write-Utf8NoBomFile -Path $summaryPath -Text ($msg + "`n")
        return [PSCustomObject]@{ Ok = $true; Built = $false; Log = $msg; LogPath = $summaryPath }
    }
    $logBuf = New-Object System.Text.StringBuilder
    $steps = @(
        @{ Name = "configure";     Exe = "cmake"; Args = @("-S", ".", "-B", "build", "-A", "x64") },
        @{ Name = "build_debug";   Exe = "cmake"; Args = @("--build", "build", "--config", "Debug", "--parallel") },
        @{ Name = "build_release"; Exe = "cmake"; Args = @("--build", "build", "--config", "Release", "--parallel") },
        @{ Name = "ctest_debug";   Exe = "ctest"; Args = @("--test-dir", "build", "-C", "Debug", "--output-on-failure", "--no-tests=error") },
        @{ Name = "ctest_release"; Exe = "ctest"; Args = @("--test-dir", "build", "-C", "Release", "--output-on-failure", "--no-tests=error") }
    )
    foreach ($s in $steps) {
        Write-Host "[gate] $($s.Name)..."
        $res = Invoke-Native -Exe $s.Exe -ArgList $s.Args -AllowFailure
        [void]$logBuf.AppendLine("=== $($s.Name) (exit $($res.ExitCode)) ===")
        [void]$logBuf.AppendLine($res.Text)
        if ($res.ExitCode -ne 0) {
            $failPath = Join-Path $LogDir "${TagSafe}_build_fail.log"
            Write-Utf8NoBomFile -Path $failPath -Text $logBuf.ToString()
            return [PSCustomObject]@{ Ok = $false; Built = $true; Log = "Failed at $($s.Name) (exit $($res.ExitCode)). See $failPath"; LogPath = $failPath }
        }
        if ($s.Name -like "build_*") {
            if ($res.Text -match 'warning (C|LNK)\d+:') {
                $warnPath = Join-Path $LogDir "${TagSafe}_warnings.log"
                Write-Utf8NoBomFile -Path $warnPath -Text $logBuf.ToString()
                return [PSCustomObject]@{ Ok = $false; Built = $true; Log = "Compiler/linker warnings detected in $($s.Name). Zero warnings required. See $warnPath"; LogPath = $warnPath }
            }
        }
    }
    Write-Utf8NoBomFile -Path $summaryPath -Text $logBuf.ToString()
    return [PSCustomObject]@{
        Ok      = $true
        Built   = $true
        Log     = "Configure + Debug/Release builds (zero warnings) + Debug/Release ctest passed."
        LogPath = $summaryPath
    }
}

function Invoke-ResearchStage {
    param(
        [string]$StepId,
        [int]$Attempt,
        [string]$BasePrompt,
        [string]$PriorFeedback,
        [string]$LoopDir,
        [string]$LogDir
    )
    $outPath = Join-Path $LoopDir "research_notes.md"
    if (Test-Path $outPath) {
        Remove-Item -Force $outPath
    }
    $researchPromptPath = Join-Path $LoopDir "current_research_prompt.md"
    $rp = @(
        "READ-ONLY RESEARCH STAGE FOR STEP: $StepId (attempt $Attempt)",
        "",
        "GOAL",
        "Inspect the relevant repository files, headers, v2_handoff/ invariants,",
        "and prior failure feedback (if any). Produce a crisp, factual implementation",
        "brief in .loop/research_notes.md so the writer stage can succeed cleanly",
        "in one focused pass.",
        "",
        "STRICT RULES",
        "- Do NOT create, edit, move, or delete any file outside .loop/research_notes.md.",
        "- Do NOT run git commit, push, tag, or gh release commands.",
        "- Keep .loop/research_notes.md pure ASCII, concise (under 150 lines), no fluff.",
        "- Cite exact file paths, symbol names, byte offsets, and INV-XX numbers.",
        "- Call out edge cases, Debug-vs-Release risks, and exact test assertions needed.",
        "",
        "TASK PROMPT TO PREPARE FOR:",
        $BasePrompt
    ) -join "`n"
    if ($PriorFeedback.Length -gt 0) {
        $rp += "`n`nPRIOR FAILURE TO ROOT-CAUSE:`n$PriorFeedback`n"
    }
    Write-Utf8NoBomFile -Path $researchPromptPath -Text ($rp + "`n")

    $beforeFp = Get-TreeFingerprint
    $stamp = (Get-Date).ToUniversalTime().ToString("yyyyMMddTHHmmssZ")
    $logPath = Join-Path $LogDir "${StepId}_a${Attempt}_${stamp}_research.jsonl"
    $qwenArgs = @(
        "-p", "Read .loop/current_research_prompt.md and write .loop/research_notes.md only.",
        "--approval-mode", $ApprovalMode,
        "--max-session-turns", "20",
        "--max-wall-time", "10m",
        "--max-tool-calls", "60",
        "--output-format", "stream-json",
        "--include-partial-messages"
    )
    if ($ExtraReadDirs.Count -gt 0) {
        $qwenArgs += @("--include-directories", ($ExtraReadDirs -join ","))
    }
    Write-Host "[research] Running read-only research for $StepId..."
    $res = Invoke-QwenStream -StageLabel "research" -ArgList $qwenArgs -LogPath $logPath
    $afterFp = Get-TreeFingerprint
    if ($afterFp -ne $beforeFp) {
        throw "Research stage violated read-only contract by modifying repository files outside .loop/. Inspect git status."
    }
    if ($res.ExitCode -ne 0 -or -not (Test-Path $outPath)) {
        Write-Host "[research] Research exited $($res.ExitCode) or wrote no notes; continuing without brief."
        return ""
    }
    return [System.IO.File]::ReadAllText($outPath, $script:Utf8NoBom)
}

function Build-AuditInputFile {
    param(
        [string]$StepId,
        [string]$BasePrompt,
        [string]$BuildSummary,
        [string]$LoopDir
    )
    $diffRes = Invoke-Native -Exe "git" -ArgList @("diff", "HEAD", "--", ".", ":!v2_handoff", ":!data", ":!build", ":!.loop", ":!logs", ":!runs") -AllowFailure
    $untrackedRes = Invoke-Native -Exe "git" -ArgList @("ls-files", "--others", "--exclude-standard") -AllowFailure
    $untrackedList = New-Object System.Collections.Generic.List[string]
    foreach ($u in ($untrackedRes.Text -split "`n")) {
        $t = $u.Trim()
        if ($t.Length -eq 0) { continue }
        if (Test-IgnoredPath $t) { continue }
        $untrackedList.Add($t)
    }
    $diffText = $diffRes.Text
    if ($diffText.Length -gt 60000) {
        $diffText = $diffText.Substring(0, 60000) + "`n... [DIFF TRUNCATED AT 60000 CHARS - INSPECT FILES DIRECTLY] ..."
    }
    $buf = New-Object System.Text.StringBuilder
    [void]$buf.AppendLine("# AUDIT INPUT FOR STEP: $StepId")
    [void]$buf.AppendLine("")
    [void]$buf.AppendLine("## Build / Test Status")
    [void]$buf.AppendLine($BuildSummary)
    [void]$buf.AppendLine("")
    [void]$buf.AppendLine("## Gate Specification")
    [void]$buf.AppendLine($BasePrompt)
    [void]$buf.AppendLine("")
    [void]$buf.AppendLine("## New Untracked Files")
    if ($untrackedList.Count -eq 0) {
        [void]$buf.AppendLine("(none)")
    } else {
        foreach ($uf in $untrackedList) {
            [void]$buf.AppendLine("- $uf")
        }
    }
    [void]$buf.AppendLine("")
    [void]$buf.AppendLine("## Tracked Diff vs HEAD")
    [void]$buf.AppendLine($diffText)
    [void]$buf.AppendLine("")
    [void]$buf.AppendLine("## Untracked File Previews (first 200 lines each, max 60000 chars total)")
    $budget = 60000
    foreach ($uf in $untrackedList) {
        if ($budget -le 0) {
            [void]$buf.AppendLine("... [UNTRACKED PREVIEW BUDGET EXHAUSTED - INSPECT REMAINING FILES DIRECTLY] ...")
            break
        }
        $ext = [System.IO.Path]::GetExtension($uf).ToLowerInvariant()
        if ($script:BinaryExts -contains $ext) { continue }
        $full = Join-Path $RepoRoot ($uf -replace "/", "\")
        if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { continue }
        $lines = [System.IO.File]::ReadAllLines($full, $script:Utf8NoBom)
        if ($lines.Length -eq 0) {
            $chunk = "(empty file)"
        } else {
            $take = [Math]::Min($lines.Length, 200)
            $chunk = ($lines[0..($take - 1)] -join "`n")
        }
        if ($chunk.Length -gt $budget) {
            $chunk = $chunk.Substring(0, $budget) + "`n... [TRUNCATED] ..."
        }
        $budget -= $chunk.Length
        [void]$buf.AppendLine("### FILE: $uf ($($lines.Length) lines)")
        [void]$buf.AppendLine($chunk)
        [void]$buf.AppendLine("")
    }
    $path = Join-Path $LoopDir "audit_input.md"
    Write-Utf8NoBomFile -Path $path -Text $buf.ToString()
    return $path
}

function Invoke-AuditStage {
    param(
        [string]$StepId,
        [int]$Attempt,
        [string]$BasePrompt,
        [string]$BuildSummary,
        [string]$LoopDir,
        [string]$LogDir
    )
    $verdictPath = Join-Path $LoopDir "audit_verdict.json"
    if (Test-Path $verdictPath) {
        Remove-Item -Force $verdictPath
    }
    [void](Build-AuditInputFile -StepId $StepId -BasePrompt $BasePrompt -BuildSummary $BuildSummary -LoopDir $LoopDir)

    $auditPromptPath = Join-Path $LoopDir "current_audit_prompt.md"
    $ap = @(
        "READ-ONLY AUDIT + CODE REVIEW STAGE FOR STEP: $StepId (attempt $Attempt)",
        "",
        "ROLE",
        "You are an independent strict code/architecture reviewer. You did NOT write",
        "this change. Assume bugs, hidden assumptions, and invariant leaks exist until",
        "disproven by the code and tests.",
        "",
        "INSTRUCTIONS",
        "1. Read .loop/audit_input.md and v2_handoff/03_LESSONS_AND_INVARIANTS.md.",
        "2. Inspect any changed or new file directly if truncated or unclear.",
        "3. Check specifically for:",
        "   - Violations of INV-01 through INV-24 (precision, ULP expression trees,",
        "     queried==meshed parity, no memcmp on struct padding, no silent drops,",
        "     thread joins on exit, scoped invalidation, honest telemetry, ASCII/BOM).",
        "   - Scope creep, dead flags, dual paths, or missing negative/edge tests.",
        "   - Tests that check the wrong thing (stubs, zero-data goldens, hardcoded lies).",
        "   - Contradictions in docs/ARCHITECTURE.md, docs/PLAN.md, docs/PROGRESS.md,",
        "     and state.json (including Q1-Q9, C1-C6, and Vulkan/Phase 0.5 seams).",
        "4. Write ONLY .loop/audit_verdict.json using pure ASCII JSON with this schema:",
        "   {",
        "     `"verdict`": `"PASS`" or `"FAIL`",",
        "     `"summary`": `"one short sentence`",",
        "     `"findings`": [",
        "       {",
        "         `"severity`": `"BLOCKER`" or `"MAJOR`" or `"MINOR`",",
        "         `"invariant`": `"INV-XX or SCOPE`",",
        "         `"location`": `"path:line`",",
        "         `"issue`": `"concrete defect`",",
        "         `"fix`": `"minimal concrete fix`"",
        "       }",
        "     ]",
        "   }",
        "   Set verdict to FAIL if ANY BLOCKER or MAJOR finding exists. Only MINOR",
        "   nits may accompany PASS.",
        "5. Do NOT create, edit, move, or delete ANY file outside .loop/audit_verdict.json.",
        "6. Do NOT run git commit, push, tag, or gh release commands."
    ) -join "`n"
    Write-Utf8NoBomFile -Path $auditPromptPath -Text ($ap + "`n")

    $beforeFp = Get-TreeFingerprint
    $stamp = (Get-Date).ToUniversalTime().ToString("yyyyMMddTHHmmssZ")
    $logPath = Join-Path $LogDir "${StepId}_a${Attempt}_${stamp}_audit.jsonl"
    $qwenArgs = @(
        "-p", "Read .loop/current_audit_prompt.md and write .loop/audit_verdict.json only.",
        "--approval-mode", $ApprovalMode,
        "--max-session-turns", "25",
        "--max-wall-time", "12m",
        "--max-tool-calls", "60",
        "--output-format", "stream-json",
        "--include-partial-messages"
    )
    Write-Host "[audit] Running independent read-only audit for $StepId..."
    $res = Invoke-QwenStream -StageLabel "audit" -ArgList $qwenArgs -LogPath $logPath

    $afterFp = Get-TreeFingerprint
    if ($afterFp -ne $beforeFp) {
        return [PSCustomObject]@{
            Ok        = $false
            Feedback  = "Audit stage modified repository files outside .loop/. Re-check git status before retrying."
            SummaryMd = "## Audit Verdict: FAILED (read-only violation)`n"
        }
    }
    if ($res.ExitCode -ne 0) {
        return [PSCustomObject]@{
            Ok        = $false
            Feedback  = "Audit stage failed (qwen exit $($res.ExitCode)). See $logPath"
            SummaryMd = "## Audit Verdict: FAILED (exit $($res.ExitCode))`n"
        }
    }
    if (-not (Test-Path $verdictPath)) {
        return [PSCustomObject]@{
            Ok        = $false
            Feedback  = "Audit stage did not write .loop/audit_verdict.json."
            SummaryMd = "## Audit Verdict: MISSING VERDICT FILE`n"
        }
    }
    $raw = [System.IO.File]::ReadAllText($verdictPath, $script:Utf8NoBom)
    $savedVerdict = Join-Path $LogDir "${StepId}_a${Attempt}_audit_verdict.json"
    Write-Utf8NoBomFile -Path $savedVerdict -Text $raw

    $obj = $null
    try {
        $obj = $raw | ConvertFrom-Json
    } catch {
        return [PSCustomObject]@{
            Ok        = $false
            Feedback  = "Audit verdict JSON failed to parse: $($_.Exception.Message)"
            SummaryMd = "## Audit Verdict: PARSE ERROR`n"
        }
    }
    $verdict = if (Has-Prop $obj "verdict") { $obj.verdict.ToString().Trim().ToUpperInvariant() } else { "FAIL" }
    $summary = if (Has-Prop $obj "summary") { $obj.summary.ToString().Trim() } else { "(no summary)" }
    $findings = @()
    if ((Has-Prop $obj "findings") -and ($null -ne $obj.findings)) {
        $findings = @($obj.findings)
    }
    $blocking = @()
    $mdLines = New-Object System.Collections.Generic.List[string]
    $mdLines.Add("## Audit Verdict: $verdict")
    $mdLines.Add("")
    $mdLines.Add("- Summary: $summary")
    if ($findings.Count -gt 0) {
        $mdLines.Add("- Findings ($($findings.Count)):")
        foreach ($f in $findings) {
            $sev = if (Has-Prop $f "severity") { $f.severity.ToString().ToUpperInvariant() } else { "MAJOR" }
            $inv = if (Has-Prop $f "invariant") { $f.invariant.ToString() } else { "GENERAL" }
            $loc = if (Has-Prop $f "location") { $f.location.ToString() } else { "unknown" }
            $iss = if (Has-Prop $f "issue") { $f.issue.ToString() } else { "" }
            $fix = if (Has-Prop $f "fix") { $f.fix.ToString() } else { "" }
            $line = "  - [$sev] [$inv] $loc - $iss (Fix: $fix)"
            $mdLines.Add($line)
            if ($sev -eq "BLOCKER" -or $sev -eq "MAJOR") {
                $blocking += $line
            }
        }
    } else {
        $mdLines.Add("- Findings: none")
    }
    $mdText = ($mdLines -join "`n") + "`n"
    if ($verdict -ne "PASS" -or $blocking.Count -gt 0) {
        $fb = "Independent audit returned $verdict ($($blocking.Count) blocking finding(s)):`n" + ($blocking -join "`n")
        return [PSCustomObject]@{ Ok = $false; Feedback = $fb; SummaryMd = $mdText }
    }
    return [PSCustomObject]@{ Ok = $true; Feedback = ""; SummaryMd = $mdText }
}

function New-ZipFromStage {
    param([string]$StageDir, [string]$ZipPath)
    if (Test-Path $ZipPath) {
        Remove-Item -Force $ZipPath
    }
    Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $ZipPath -Force
    Remove-Item -Recurse -Force $StageDir
}

function New-ReleaseBundle {
    param(
        [string]$ReleaseTag,
        [string]$StepId,
        [string]$PkgDir,
        [bool]$HasBuiltBinaries,
        [string]$BuildLogPath,
        [string]$AuditSummaryMd
    )
    $assets = New-Object System.Collections.Generic.List[string]
    $tagDir = Join-Path $PkgDir $ReleaseTag
    if (Test-Path $tagDir) {
        Remove-Item -Recurse -Force $tagDir
    }
    New-Item -ItemType Directory -Force -Path $tagDir | Out-Null

    if ($HasBuiltBinaries) {
        $relDir = Join-Path $RepoRoot "build\Release"
        if (Test-Path $relDir) {
            $allExes = @(Get-ChildItem -Path $relDir -Filter "*.exe" -File)
            $runtimeExes = @($allExes | Where-Object { -not (Test-IsTestExeName $_.Name) })
            $testExes = @($allExes | Where-Object { Test-IsTestExeName $_.Name })
            $dlls = @(Get-ChildItem -Path $relDir -Filter "*.dll" -File)

            if ($runtimeExes.Count -gt 0) {
                $rtStage = Join-Path $tagDir "stage_runtime"
                New-Item -ItemType Directory -Force -Path $rtStage | Out-Null
                foreach ($f in $runtimeExes) { Copy-Item -Force $f.FullName (Join-Path $rtStage $f.Name) }
                foreach ($d in $dlls) { Copy-Item -Force $d.FullName (Join-Path $rtStage $d.Name) }
                foreach ($sub in @("shaders", "configs", "assets")) {
                    $srcRel = Join-Path $relDir $sub
                    $srcRoot = Join-Path $RepoRoot $sub
                    if (Test-Path $srcRel) {
                        Copy-Item -Recurse -Force $srcRel (Join-Path $rtStage $sub)
                    } elseif (Test-Path $srcRoot) {
                        Copy-Item -Recurse -Force $srcRoot (Join-Path $rtStage $sub)
                    }
                }
                $readme = @(
                    "polanaearthv2 release: $ReleaseTag",
                    "step_id: $StepId",
                    "",
                    "NOTE: External terrain/DEM assets under data/ are not bundled in",
                    "GitHub Releases. Place or junction data/ next to the executable.",
                    "Verify archive hashes with SHA256SUMS.txt on the release page."
                ) -join "`n"
                Write-Utf8NoBomFile -Path (Join-Path $rtStage "README_RELEASE.txt") -Text ($readme + "`n")
                $rtZip = Join-Path $tagDir "polanaearthv2_${ReleaseTag}_win64.zip"
                New-ZipFromStage -StageDir $rtStage -ZipPath $rtZip
                $assets.Add($rtZip)
            }

            if ($testExes.Count -gt 0) {
                $tStage = Join-Path $tagDir "stage_tests"
                New-Item -ItemType Directory -Force -Path $tStage | Out-Null
                foreach ($f in $testExes) { Copy-Item -Force $f.FullName (Join-Path $tStage $f.Name) }
                foreach ($d in $dlls) { Copy-Item -Force $d.FullName (Join-Path $tStage $d.Name) }
                $tZip = Join-Path $tagDir "polanaearthv2_${ReleaseTag}_tests_win64.zip"
                New-ZipFromStage -StageDir $tStage -ZipPath $tZip
                $assets.Add($tZip)
            }
        }
    } else {
        $docsStage = Join-Path $tagDir "stage_docs"
        New-Item -ItemType Directory -Force -Path $docsStage | Out-Null
        if (Test-Path (Join-Path $RepoRoot "docs")) {
            Copy-Item -Recurse -Force (Join-Path $RepoRoot "docs") (Join-Path $docsStage "docs")
        }
        if (Test-Path (Join-Path $RepoRoot "state.json")) {
            Copy-Item -Force (Join-Path $RepoRoot "state.json") (Join-Path $docsStage "state.json")
        }
        $docZip = Join-Path $tagDir "polanaearthv2_${ReleaseTag}_docs.zip"
        New-ZipFromStage -StageDir $docsStage -ZipPath $docZip
        $assets.Add($docZip)
    }

    # Per-step visual checkpoint captures (never committed to git)
    $stepSafe = $StepId -replace '[^A-Za-z0-9._-]', '_'
    $shotDir = Join-Path $RepoRoot "runs\$stepSafe\release_shots"
    if (Test-Path $shotDir) {
        $shots = @(Get-ChildItem -Path $shotDir -File | Where-Object { @(".png", ".bmp", ".jpg", ".jpeg") -contains $_.Extension.ToLowerInvariant() })
        foreach ($sh in $shots) {
            $dst = Join-Path $tagDir $sh.Name
            Copy-Item -Force $sh.FullName $dst
            $assets.Add($dst)
        }
    }

    # Standalone readable verification files
    if ($BuildLogPath -and (Test-Path $BuildLogPath)) {
        $buildDst = Join-Path $tagDir "build_test_summary.log"
        Copy-Item -Force $BuildLogPath $buildDst
        $assets.Add($buildDst)
    }
    $auditDst = Join-Path $tagDir "audit_summary.md"
    Write-Utf8NoBomFile -Path $auditDst -Text $AuditSummaryMd
    $assets.Add($auditDst)

    # SHA256SUMS.txt covering every uploaded asset
    $sumLines = New-Object System.Collections.Generic.List[string]
    foreach ($a in $assets) {
        $h = (Get-FileHash -Algorithm SHA256 -Path $a).Hash.ToLowerInvariant()
        $name = [System.IO.Path]::GetFileName($a)
        $sumLines.Add("$h *$name")
    }
    $sumsPath = Join-Path $tagDir "SHA256SUMS.txt"
    Write-Utf8NoBomFile -Path $sumsPath -Text (($sumLines -join "`n") + "`n")
    $assets.Add($sumsPath)

    return $assets.ToArray()
}

function Publish-ToGitHub {
    param(
        [PSCustomObject]$State,
        [string]$BuildSummary,
        [string]$BuildLogPath,
        [string]$AuditSummaryMd,
        [string]$LogDir,
        [bool]$HasBuiltBinaries
    )
    $tag = $State.release_tag.Trim()
    $title = $State.release_title.Trim()
    $stepId = $State.current_step_id.Trim()
    $stepTitle = $State.current_step_title.Trim()

    if ($tag -notmatch '^[A-Za-z0-9._-]+$') {
        throw "Invalid release_tag format: '$tag'"
    }
    $localTag = Invoke-Native -Exe "git" -ArgList @("tag", "-l", $tag)
    if ($localTag.Text.Trim().Length -gt 0) {
        throw "Git tag already exists locally: $tag"
    }
    $remoteTag = Invoke-Native -Exe "git" -ArgList @("ls-remote", "--tags", "origin", "refs/tags/$tag")
    if ($remoteTag.Text.Trim().Length -gt 0) {
        throw "Git tag already exists on origin: $tag"
    }

    Invoke-Native -Exe "git" -ArgList @("add", "-A") | Out-Null

    $stagedRes = Invoke-Native -Exe "git" -ArgList @("diff", "--cached", "--name-only")
    $stagedFiles = @($stagedRes.Text -split "`n" | Where-Object { $_.Trim().Length -gt 0 })
    if ($stagedFiles.Count -eq 0) {
        throw "Nothing staged to commit for gate $stepId."
    }
    foreach ($sfRaw in $stagedFiles) {
        $sf = $sfRaw.Trim()
        if (Test-IgnoredPath $sf) {
            Invoke-Native -Exe "git" -ArgList @("reset") -AllowFailure | Out-Null
            throw "Refusing to commit forbidden path: $sf"
        }
        $sfFull = Join-Path $RepoRoot ($sf -replace "/", "\")
        if (Test-Path -LiteralPath $sfFull -PathType Leaf) {
            $len = (Get-Item -LiteralPath $sfFull).Length
            if ($len -gt 26214400) {
                Invoke-Native -Exe "git" -ArgList @("reset") -AllowFailure | Out-Null
                throw "Refusing to commit file larger than 25 MiB: $sf ($len bytes)"
            }
        }
    }

    $commitMsg = "${stepId}: ${stepTitle}"
    Write-Host "[github] Committing: $commitMsg"
    Invoke-Native -Exe "git" -ArgList @("commit", "-m", $commitMsg) -Echo | Out-Null

    $shaRes = Invoke-Native -Exe "git" -ArgList @("rev-parse", "HEAD")
    $commitSha = $shaRes.Text.Trim()

    Write-Host "[github] Pushing branch main..."
    Invoke-Native -Exe "git" -ArgList @("push", "origin", "main") -Echo | Out-Null

    Write-Host "[github] Creating and pushing tag $tag..."
    Invoke-Native -Exe "git" -ArgList @("tag", "-a", $tag, "-m", $title) -Echo | Out-Null
    Invoke-Native -Exe "git" -ArgList @("push", "origin", $tag) -Echo | Out-Null

    $pkgDir = Join-Path $LogDir "release_pkgs"
    New-Item -ItemType Directory -Force -Path $pkgDir | Out-Null
    $assetFiles = @(New-ReleaseBundle -ReleaseTag $tag -StepId $stepId -PkgDir $pkgDir -HasBuiltBinaries $HasBuiltBinaries -BuildLogPath $BuildLogPath -AuditSummaryMd $AuditSummaryMd)

    $notesPath = Join-Path $LogDir "${tag}_release_notes.md"
    $summaryFull = Join-Path $RepoRoot ($State.summary_file -replace "/", "\")
    $summaryText = [System.IO.File]::ReadAllText($summaryFull, $script:Utf8NoBom)
    $tail = $summaryText
    if ($tail.Length -gt 6000) {
        $tail = $tail.Substring($tail.Length - 6000)
    }
    $notes = @(
        "## $title",
        "",
        "- Step ID: $stepId",
        "- Commit: $commitSha",
        "- Status: $($State.status)",
        "- Verification: $BuildSummary",
        "- ASCII/BOM check: PASSED",
        "",
        $AuditSummaryMd.Trim(),
        "",
        "## Progress Excerpt",
        "",
        $tail
    ) -join "`n"
    Write-Utf8NoBomFile -Path $notesPath -Text ($notes + "`n")

    $ghArgs = @("release", "create", $tag)
    foreach ($af in $assetFiles) {
        $ghArgs += $af
    }
    $ghArgs += @("--target", $commitSha, "--title", $title, "--notes-file", $notesPath)
    if ((Has-Prop $State "is_prerelease") -and [bool]$State.is_prerelease) {
        $ghArgs += "--prerelease"
    }

    Write-Host "[github] Publishing release $tag with $($assetFiles.Count) asset(s)..."
    Invoke-Native -Exe "gh" -ArgList $ghArgs -Echo | Out-Null

    Write-Host "[github] Verifying release $tag..."
    Invoke-Native -Exe "gh" -ArgList @("release", "view", $tag) | Out-Null
    Write-Host "[github] Published and verified: $tag ($commitSha)"
}

function Read-StateJson {
    $path = Join-Path $RepoRoot "state.json"
    if (-not (Test-Path $path)) {
        throw "Missing state.json at $path"
    }
    $raw = [System.IO.File]::ReadAllText($path, $script:Utf8NoBom)
    $obj = $raw | ConvertFrom-Json
    if (-not (Has-Prop $obj "schema_version") -or $obj.schema_version -ne 1) {
        throw "Unsupported or missing state.json schema_version."
    }
    return [PSCustomObject]@{ Raw = $raw; Data = $obj }
}

function Validate-StepState {
    param(
        [PSCustomObject]$Post,
        [string]$PreRaw,
        [string]$ExpectedStepId,
        [string]$LastCompletedStepId
    )
    $errs = New-Object System.Collections.Generic.List[string]
    $d = $Post.Data
    $validStatuses = @("CONTINUE", "HUMAN_CHECKPOINT", "COMPLETE", "BLOCKED")

    foreach ($req in @("status", "current_step_id", "current_step_title", "release_tag", "release_title", "summary_file")) {
        if (-not (Has-Prop $d $req) -or $null -eq $d.$req -or $d.$req.ToString().Trim().Length -eq 0) {
            $errs.Add("Missing or empty required field '$req' in state.json.")
        }
    }
    if ($errs.Count -gt 0) {
        return $errs.ToArray()
    }

    $status = $d.status.ToString().Trim()
    $curId = $d.current_step_id.ToString().Trim()
    $relTag = $d.release_tag.ToString().Trim()
    $relTitle = $d.release_title.ToString().Trim()
    $sumRel = $d.summary_file.ToString().Trim()

    if ($validStatuses -notcontains $status) {
        $errs.Add("Invalid status '$status'.")
    }
    if ($curId -ne $ExpectedStepId) {
        $errs.Add("current_step_id must be '$ExpectedStepId', got '$curId'.")
    }
    if ($curId -eq $LastCompletedStepId -and $Post.Raw -eq $PreRaw) {
        $errs.Add("state.json was not updated.")
    }
    if ($relTag -notmatch '^[A-Za-z0-9._-]+$') {
        $errs.Add("release_tag must match ^[A-Za-z0-9._-]+$, got '$relTag'.")
    }
    if ($relTitle.Length -eq 0) {
        $errs.Add("release_title must be non-empty.")
    }
    $sumPath = Join-Path $RepoRoot ($sumRel -replace "/", "\")
    if (-not (Test-Path -LiteralPath $sumPath -PathType Leaf)) {
        $errs.Add("Missing summary_file: $sumRel")
    }
    if ($status -eq "CONTINUE" -or $status -eq "HUMAN_CHECKPOINT") {
        if (-not (Has-Prop $d "next_step_id") -or $null -eq $d.next_step_id -or $d.next_step_id.ToString().Trim().Length -eq 0) {
            $errs.Add("next_step_id must be non-empty when status is $status.")
        }
        if (-not (Has-Prop $d "next_prompt_file") -or $null -eq $d.next_prompt_file -or $d.next_prompt_file.ToString().Trim().Length -eq 0) {
            $errs.Add("next_prompt_file must be non-empty when status is $status.")
        } else {
            $npRel = $d.next_prompt_file.ToString().Trim()
            $npPath = Join-Path $RepoRoot ($npRel -replace "/", "\")
            if (-not (Test-Path -LiteralPath $npPath -PathType Leaf) -or (Get-Item -LiteralPath $npPath).Length -eq 0) {
                $errs.Add("Missing or empty next_prompt_file: $npRel")
            }
        }
    }
    return $errs.ToArray()
}

# --- Main Loop ---
Set-Location $RepoRoot
$RepoRoot = (Get-Location).Path
$ExpectedNorm = Normalize-RemoteUrl $ExpectedRemote
Assert-Prerequisites -ExpectedNorm $ExpectedNorm

$LoopDir = Join-Path $RepoRoot ".loop"
$LogDir = Join-Path $LoopDir "logs"
$RunnerStatePath = Join-Path $LoopDir "runner_state.json"
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

if (Test-Path $RunnerStatePath) {
    $runnerState = [System.IO.File]::ReadAllText($RunnerStatePath, $script:Utf8NoBom) | ConvertFrom-Json
} else {
    $seed = Read-StateJson
    $runnerState = [PSCustomObject]@{
        last_completed_step_id = $seed.Data.current_step_id
        completed_steps        = 0
    }
    Write-Utf8NoBomFile -Path $RunnerStatePath -Text (($runnerState | ConvertTo-Json -Depth 6) + "`n")
}

for ($stepNum = 1; $stepNum -le $MaxSteps; $stepNum++) {
    $stateObj = Read-StateJson
    $st = $stateObj.Data

    if ($st.status -eq "COMPLETE") {
        Write-Host "[loop] Project status is COMPLETE at $($st.current_step_id)."
        break
    }
    if ($st.status -eq "BLOCKED") {
        $blockNotes = if (Has-Prop $st "human_checkpoint_notes") { $st.human_checkpoint_notes } else { "(no notes)" }
        throw "[loop] Blocked at $($st.current_step_id): $blockNotes"
    }
    if ($st.status -eq "HUMAN_CHECKPOINT" -or ((Has-Prop $st "needs_human_checkpoint") -and [bool]$st.needs_human_checkpoint)) {
        $hcId = if (Has-Prop $st "human_checkpoint_id") { $st.human_checkpoint_id } else { "HC-UNKNOWN" }
        $hcNotes = if (Has-Prop $st "human_checkpoint_notes") { $st.human_checkpoint_notes } else { "(no notes)" }
        $nextIdLog = if (Has-Prop $st "next_step_id") { $st.next_step_id } else { "(unset)" }
        $nextTitleLog = if (Has-Prop $st "next_step_title") { $st.next_step_title } else { "" }
        Write-Host ""
        Write-Host "========================================================="
        Write-Host "[HUMAN CHECKPOINT] $hcId (after $($st.current_step_id))"
        Write-Host "Notes: $hcNotes"
        Write-Host "Next step: $nextIdLog - $nextTitleLog"
        Write-Host "========================================================="
        if (-not $AutoApproveCheckpoints) {
            $reply = Read-Host "Inspect docs/build/visuals. Type APPROVE to continue, anything else to pause"
            if ($reply -ne "APPROVE") {
                Write-Host "[loop] Paused cleanly at checkpoint $hcId."
                break
            }
        }
        $st.status = "CONTINUE"
        if (Has-Prop $st "needs_human_checkpoint") {
            $st.needs_human_checkpoint = $false
        } else {
            $st | Add-Member -NotePropertyName "needs_human_checkpoint" -NotePropertyValue $false
        }
        Write-Utf8NoBomFile -Path (Join-Path $RepoRoot "state.json") -Text (($st | ConvertTo-Json -Depth 10) + "`n")
        Invoke-Native -Exe "git" -ArgList @("add", "state.json") | Out-Null
        $diffCheck = Invoke-Native -Exe "git" -ArgList @("diff", "--cached", "--quiet") -AllowFailure
        if ($diffCheck.ExitCode -ne 0) {
            Invoke-Native -Exe "git" -ArgList @("commit", "-m", "checkpoint: approve $hcId") | Out-Null
            Invoke-Native -Exe "git" -ArgList @("push", "origin", "main") | Out-Null
        }
        $stateObj = Read-StateJson
        $st = $stateObj.Data
    }

    $targetStepId = $st.next_step_id.ToString().Trim()
    $stepSafe = $targetStepId -replace '[^A-Za-z0-9._-]', '_'
    $targetPromptRel = $st.next_prompt_file.ToString().Trim()
    $targetPromptPath = Join-Path $RepoRoot ($targetPromptRel -replace "/", "\")
    if (-not (Test-Path -LiteralPath $targetPromptPath -PathType Leaf)) {
        throw "Next prompt file missing: $targetPromptPath"
    }

    $basePrompt = [System.IO.File]::ReadAllText($targetPromptPath, $script:Utf8NoBom)
    $needResearch = $ForceResearch.IsPresent -or ((Has-Prop $st "run_research") -and [bool]$st.run_research)
    $feedback = ""
    $passed = $false

    for ($attempt = 1; $attempt -le ($MaxRetries + 1); $attempt++) {
        Write-Host ""
        Write-Host "---------------------------------------------------------"
        Write-Host "[loop] Step $stepNum/$MaxSteps | $targetStepId | Attempt $attempt/$($MaxRetries + 1)"
        Write-Host "---------------------------------------------------------"

        # 1. Optional read-only research stage (explicit flag, -ForceResearch, or retry 2+)
        $researchBrief = ""
        if ($needResearch -or $attempt -ge 2) {
            $researchBrief = Invoke-ResearchStage -StepId $targetStepId -Attempt $attempt -BasePrompt $basePrompt -PriorFeedback $feedback -LoopDir $LoopDir -LogDir $LogDir
        }

        # Clear only this step's release_shots folder before each writer attempt
        $stepShotDir = Join-Path $RepoRoot "runs\$stepSafe\release_shots"
        if (Test-Path $stepShotDir) {
            Remove-Item -Recurse -Force $stepShotDir
        }

        # 2. Writer stage (fresh session)
        $footer = @(
            "",
            "---",
            "RUNNER CONTRACT (MANDATORY)",
            "- Expected current_step_id in state.json: $targetStepId",
            "- Do NOT run git commit, git push, git tag, or gh release commands.",
            "  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,",
            "  runs ctest Debug+Release, executes an independent read-only audit,",
            "  commits, tags, pushes, and publishes GitHub Release bundles.",
            "- Keep all tracked files strictly pure ASCII (no BOM, no emojis).",
            "- Never modify files inside v2_handoff/ or .loop/.",
            "- If the step produces visual captures meant for the release page,",
            "  save them under runs/$stepSafe/release_shots/ (never commit images to git).",
            "  This folder is cleared before each attempt, so regenerate shots on retry.",
            "- Before exiting, update docs/PROGRESS.md, write the prompt for the",
            "  next gate into next_prompt_file (if not COMPLETE), and update",
            "  state.json with a UNIQUE release_tag, release_title, optional",
            "  run_research (true only for high-risk/unknown next gates), and status",
            "  (CONTINUE, HUMAN_CHECKPOINT, COMPLETE, or BLOCKED)."
        ) -join "`n"

        $composedPrompt = $basePrompt + "`n" + $footer
        if ($researchBrief.Length -gt 0) {
            $composedPrompt += "`n`nREAD-ONLY RESEARCH BRIEF:`n$researchBrief`n"
        }
        if ($feedback.Length -gt 0) {
            $composedPrompt += "`n`nPREVIOUS ATTEMPT FAILED - FIX THIS EXACTLY:`n$feedback`n"
        }

        $currentPromptPath = Join-Path $LoopDir "current_prompt.md"
        Write-Utf8NoBomFile -Path $currentPromptPath -Text $composedPrompt

        $preState = Read-StateJson
        $stamp = (Get-Date).ToUniversalTime().ToString("yyyyMMddTHHmmssZ")
        $qwenLog = Join-Path $LogDir "${targetStepId}_a${attempt}_${stamp}_writer.jsonl"

        $qwenArgs = @(
            "-p", "Read .loop/current_prompt.md and execute it completely. Obey every rule in the Runner Contract footer.",
            "--approval-mode", $ApprovalMode,
            "--max-session-turns", $MaxSessionTurns.ToString(),
            "--max-wall-time", $MaxWallTime,
            "--max-tool-calls", $MaxToolCalls.ToString(),
            "--output-format", "stream-json",
            "--include-partial-messages"
        )
        if ($ExtraReadDirs.Count -gt 0) {
            $qwenArgs += @("--include-directories", ($ExtraReadDirs -join ","))
        }

        Write-Host "[writer] Executing $targetStepId..."
        $qRes = Invoke-QwenStream -StageLabel "writer" -ArgList $qwenArgs -LogPath $qwenLog

        if ($qRes.ExitCode -ne 0) {
            $reason = "qwen exited with code $($qRes.ExitCode)"
            if ($qRes.ExitCode -eq 53) { $reason = "qwen hit --max-session-turns (exit 53)" }
            if ($qRes.ExitCode -eq 55) { $reason = "qwen hit --max-wall-time or --max-tool-calls (exit 55)" }
            if ($qRes.ExitCode -eq 130) {
                throw "Interrupted by user (exit 130). Stopping."
            }
            Write-Host "[fail] $reason (log: $qwenLog)"
            $feedback = "$reason. Resume from the current working tree, finish remaining work cleanly, and update state.json."
            continue
        }

        # 3. Validate state.json contract
        $postState = $null
        try {
            $postState = Read-StateJson
        } catch {
            $feedback = "state.json failed to parse: $($_.Exception.Message)"
            Write-Host "[fail] $feedback"
            continue
        }
        $stateErrs = @(Validate-StepState -Post $postState -PreRaw $preState.Raw -ExpectedStepId $targetStepId -LastCompletedStepId $runnerState.last_completed_step_id)
        if ($stateErrs.Count -gt 0) {
            $feedback = ($stateErrs -join "`n")
            Write-Host "[fail] state.json validation failed:`n$feedback"
            continue
        }

        # 4. Mandatory ASCII + no-BOM check (INV-24)
        $asciiErrs = @(Test-AsciiNoBom)
        if ($asciiErrs.Count -gt 0) {
            $sample = ($asciiErrs | Select-Object -First 25) -join "`n"
            $feedback = "ASCII/no-BOM scan failed ($($asciiErrs.Count) issue(s)):`n$sample"
            Write-Host "[fail] $feedback"
            continue
        }

        # 5. Mandatory CMake Debug+Release zero-warning build + ctest gate
        $tagSafe = $postState.Data.release_tag -replace '[^A-Za-z0-9._-]', '_'
        $bt = Invoke-BuildAndTestGate -LogDir $LogDir -TagSafe $tagSafe
        if (-not $bt.Ok) {
            $feedback = "Build/test gate failed: $($bt.Log)"
            Write-Host "[fail] $feedback"
            continue
        }

        # 6. Independent read-only audit + review stage
        $auditSummaryMd = "## Audit Verdict: SKIPPED (-SkipAudit)`n"
        if (-not $SkipAudit) {
            $auditRes = Invoke-AuditStage -StepId $targetStepId -Attempt $attempt -BasePrompt $basePrompt -BuildSummary $bt.Log -LoopDir $LoopDir -LogDir $LogDir
            $auditSummaryMd = $auditRes.SummaryMd
            if (-not $auditRes.Ok) {
                $feedback = $auditRes.Feedback
                Write-Host "[fail] $feedback"
                continue
            }
        }

        # 7. Mandatory GitHub publish (commit + push main + tag + release bundles + verify)
        Publish-ToGitHub -State $postState.Data -BuildSummary $bt.Log -BuildLogPath $bt.LogPath -AuditSummaryMd $auditSummaryMd -LogDir $LogDir -HasBuiltBinaries $bt.Built

        $runnerState.last_completed_step_id = $postState.Data.current_step_id
        $runnerState.completed_steps = [int]$runnerState.completed_steps + 1
        Write-Utf8NoBomFile -Path $RunnerStatePath -Text (($runnerState | ConvertTo-Json -Depth 6) + "`n")
        $passed = $true
        break
    }

    if (-not $passed) {
        throw "[halt] Step '$targetStepId' failed after $($MaxRetries + 1) attempts. Fix manually or inspect .loop/logs/. Main branch remains clean at last published gate."
    }

    if ($SingleStep) {
        Write-Host "[loop] -SingleStep complete. Published $targetStepId to GitHub."
        break
    }
}