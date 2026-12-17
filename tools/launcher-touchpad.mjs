// SPDX-License-Identifier: GPL-3.0-or-later
// Port of SardineCat alpha.34 launcher configuration to the unified transaction engine.
// Parse the launcher as data only: never execute its contents.
import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { assertUnredirectedPaths } from './setup-transaction.mjs';

const maxBytes = 1024 * 1024;
const sha = bytes => createHash('sha256').update(bytes).digest('hex');
const hexHash = value => typeof value === 'string' && /^[0-9a-f]{64}$/.test(value);
export function launcherPaths(root, userOverride=false) {
    const file = userOverride ? path.join(root,'user.ps1') : path.join(root, 'bin', 'launch.ps1');
    return {file, backup: file + '.spotify-radio-touchpad-original'};
}

const analyzer = String.raw`
$ErrorActionPreference = 'Stop'
function Parse-Launcher([string]$s) {
    $t = $null; $e = $null
    $a = [System.Management.Automation.Language.Parser]::ParseInput($s,[ref]$t,[ref]$e)
    if ($e.Count -ne 0) { throw 'Launcher syntax is not recognized.' }
    return @{ Ast=$a; Tokens=$t }
}
try {
    $s = [Text.Encoding]::Unicode.GetString([Convert]::FromBase64String([Console]::ReadLine()))
    if ($s -match '(?im)^\s*# SIG # Begin signature block') { throw 'Signed launcher left unchanged.' }
    $p = Parse-Launcher $s; $a = $p.Ast
    if ($null -eq $a.EndBlock -or -not $a.EndBlock.Unnamed -or $null -ne $a.BeginBlock -or $null -ne $a.ProcessBlock -or $null -ne $a.DynamicParamBlock -or (-not $userOverride -and $a.EndBlock.Statements.Count -eq 0)) {
        throw 'Unsupported launcher structure.'
    }
    $nl = if ($s.Contains(([string][char]13)+[char]10)) { ([string][char]13)+[char]10 } else { [string][char]10 }
    $settings = [ordered]@{ LARP_DUALSENSE='1'; LARP_DS_TOUCHPAD='map' }
    $pending = @()
    foreach ($key in $settings.Keys) {
        $value = $settings[$key]
        # Reparse after a legacy edit so subsequent AST offsets stay valid.
        $p = Parse-Launcher $s; $a = $p.Ast
        $variable = 'env:'+$key
        $refs = @($a.FindAll({param($n) $n -is [System.Management.Automation.Language.VariableExpressionAst] -and $n.VariablePath.UserPath -ieq $variable},$true))
        $mentions = @($p.Tokens | Where-Object { $_.Kind -ne 'Comment' -and $_.Text -match ([regex]::Escape($key)) })
        $line = '$env:'+$key+" = '"+$value+"'"
        if ($refs.Count -eq 0 -and $mentions.Count -eq 0) {
            if ($userOverride) { $pending += $line }
            else {
                if ($s -match '(?i)LARP_\*|LARP_\.\*|StartsWith\(\s*[''"]LARP_') { throw 'Launcher clears environment variables; controller configuration left unchanged.' }
                $i = $a.EndBlock.Statements[0].Extent.StartOffset
                $s = $s.Insert($i,$line+$nl)
            }
        } elseif ($refs.Count -eq 1 -and $mentions.Count -eq 1) {
            $assign = $refs[0].Parent
            if ($assign -isnot [System.Management.Automation.Language.AssignmentStatementAst] -or $assign.Left -ne $refs[0] -or $assign.Operator -ne 'Equals' -or $a.EndBlock.Statements -notcontains $assign) { throw 'Existing controller setting is not a simple top-level assignment.' }
            $rhs = $assign.Right.Extent.Text
            if ($rhs -match '^(?:''[A-Za-z0-9_-]+''|"[A-Za-z0-9_-]+")$') { $literal = $rhs.Substring(1,$rhs.Length-2) }
            elseif ($key -eq 'LARP_DUALSENSE' -and $rhs -match '^[01]$') { $literal = $rhs }
            else { throw 'Existing controller value is dynamic or unfamiliar.' }
            if ($literal -ceq $value) { continue }
            if ($userOverride) {
                # Keep the user's original assignment. Our owned block runs
                # afterwards; deleting it restores the original behavior.
                $pending += $line
            } else {
                if ($s -match '(?i)LARP_\*|LARP_\.\*|StartsWith\(\s*[''"]LARP_') { throw 'Launcher clears environment variables; controller configuration left unchanged.' }
                $i = $assign.Right.Extent.StartOffset
                $s = $s.Remove($i,$assign.Right.Extent.EndOffset-$i).Insert($i,"'"+$value+"'")
            }
        } else { throw 'Multiple or indirect controller references; manual review required.' }
    }
    if ($userOverride -and $pending.Count -gt 0) {
        if ($s -match '(?im)^# (?:BEGIN|END) Spotify Radio controller settings\s*$') { throw 'Existing managed controller block requires ownership verification.' }
        # Appending would be ineffective after an early exit or return.
        if (@($a.FindAll({param($n) $n -is [System.Management.Automation.Language.ReturnStatementAst] -or $n -is [System.Management.Automation.Language.ExitStatementAst] -or $n -is [System.Management.Automation.Language.ThrowStatementAst]},$true)).Count -gt 0) { throw 'User override contains a control transfer; left unchanged.' }
        if ($s.Length -gt 0 -and -not $s.EndsWith([string][char]10)) { $s += $nl }
        $s += '# BEGIN Spotify Radio controller settings'+$nl+($pending -join $nl)+$nl+'# END Spotify Radio controller settings'+$nl
    }
    $null = Parse-Launcher $s
    [Console]::WriteLine('PATCH:'+ [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($s)))
} catch { [Console]::WriteLine('SKIP:'+ $_.Exception.Message); exit 0 }
`;

function parseLauncher(text,userOverride=false) {
    if (process.platform !== 'win32' || !process.env.SystemRoot)
        throw new Error('Windows PowerShell parser unavailable.');
    const executable = path.join(process.env.SystemRoot, 'System32', 'WindowsPowerShell', 'v1.0', 'powershell.exe');
    const result = spawnSync(executable, ['-NoLogo','-NoProfile','-NonInteractive','-EncodedCommand',
        Buffer.from('$userOverride = $' + (userOverride ? 'true' : 'false') + '\n' + analyzer, 'utf16le').toString('base64')], {
        input: Buffer.from(text,'utf16le').toString('base64')+'\n',
        encoding:'utf8', windowsHide:true, timeout:15000, maxBuffer:8*maxBytes
    });
    if (result.error || result.status !== 0) throw new Error('Launcher syntax check failed.');
    const answer = result.stdout.trim();
    if (answer === 'UNCHANGED') return text;
    if (answer.startsWith('SKIP:')) throw new Error(answer.slice(5).split(/\r?\n/)[0]);
    if (!/^PATCH:[A-Za-z0-9+/]+={0,2}$/.test(answer)) throw new Error('Unexpected launcher parser output.');
    const decoded = Buffer.from(answer.slice(6),'base64');
    if (decoded.length % 2) throw new Error('Invalid launcher parser output.');
    return decoded.toString('utf16le');
}

// Strict round-trip encoding check. Unknown encodings are preserved, not guessed.
function decodeLauncher(input,allowEmpty=false) {
    if ((!input.length&&!allowEmpty) || input.length > maxBytes) throw new Error('Launcher is empty or unusually large.');
    if (input.subarray(0,4).equals(Buffer.from([255,254,0,0])) ||
        input.subarray(0,4).equals(Buffer.from([0,0,254,255]))) throw new Error('Unsupported launcher encoding.');
    let encoding='utf8', bom=0, bigEndian=false;
    if (input.subarray(0,3).equals(Buffer.from([239,187,191]))) bom=3;
    else if (input.subarray(0,2).equals(Buffer.from([255,254]))) {bom=2;encoding='utf16le';}
    else if (input.subarray(0,2).equals(Buffer.from([254,255]))) {bom=2;encoding='utf16le';bigEndian=true;}
    const raw=input.subarray(bom);
    if (encoding==='utf16le' && raw.length%2) throw new Error('Unsupported launcher encoding.');
    const text=(bigEndian?Buffer.from(raw).swap16():raw).toString(encoding);
    const encode=value=>{
        const body=Buffer.from(value,encoding);
        return bigEndian?body.swap16():body;
    };
    if (text.includes('\0') || !encode(text).equals(raw)) throw new Error('Unsupported launcher encoding.');
    return {text, encode:value=>Buffer.concat([input.subarray(0,bom),encode(value)])};
}
export function configureLauncher(input, parse = parseLauncher, userOverride=false) {
    const {text,encode}=decodeLauncher(input,userOverride);
    const edited=parse(text,userOverride);
    return edited===text?input:encode(edited);
}
// Only remove an exact, uniquely identifiable block installed by us.
// Hash the decoded block, so BOM/encoding changes do not alter ownership.
function ownedBlock(input) {
    const {text,encode}=decodeLauncher(input,true);
    const pattern=/^# BEGIN Spotify Radio controller settings\r?\n(?:\$env:LARP_DUALSENSE = '1'\r?\n)?(?:\$env:LARP_DS_TOUCHPAD = 'map'\r?\n)?# END Spotify Radio controller settings\r?\n/gm;
    const matches=[...text.matchAll(pattern)];
    if(matches.length!==1)return null;
    const block=matches[0];
    if(!block[0].includes('$env:'))return null;
    return {hash:sha(Buffer.from(block[0],'utf8')),removed:encode(text.slice(0,block.index)+text.slice(block.index+block[0].length))};
}

function readSafe(file) {
    const entry=fs.lstatSync(file,{throwIfNoEntry:false});
    if (!entry) return null;
    if (!entry.isFile() || entry.isSymbolicLink() || entry.nlink!==1 || entry.size>maxBytes)
        throw new Error('Unsafe launcher or backup path.');
    const data=fs.readFileSync(file);
    if(data.length>maxBytes) throw new Error('Launcher or backup is unusually large.');
    return data;
}

// Only the runner's exact bin/launch.ps1 and fixed backup are managed.
// Backup and replacement are staged in the same journal as the installation.
function planTouchpadFile(action,root,receipt,transaction,preparations,parse,userOverride=false) {
    const {file,backup}=launcherPaths(root,userOverride);
    const result={receipt, message:'', verify(){}};
    const note=message=>{result.message='\n'+message;return result;};
    const warning=reason=>note('Touchpad launcher unchanged: '+reason);
    if(action==='uninstall'&&!receipt)return result;
    let original, saved, next, upgrading=false, selective=false;
    try {
        if(!fs.existsSync(path.dirname(file)))return warning('bin/launch.ps1 not found; configure map manually if supported.');
        assertUnredirectedPaths([file,backup]);
        original=readSafe(file);
        saved=readSafe(backup);
        if(receipt) {
            const created=userOverride&&receipt.created===true;
            if(!hexHash(receipt.patched)||!original||
                (created?saved!==null:!hexHash(receipt.original)||!saved||sha(saved)!==receipt.original))
                return warning('launcher or backup changed; preserved for manual review.');
            if(sha(original)!==receipt.patched) {
                // A modern, installer-owned block can be removed without
                // rolling back unrelated user edits made after installation.
                const block=userOverride&&receipt.settings===2&&hexHash(receipt.block)?ownedBlock(original):null;
                if(!block||block.hash!==receipt.block)
                    return warning('launcher or backup changed; preserved for manual review.');
                if(action!=='uninstall')return note('Controller settings block retained in user.ps1; other user edits preserved.');
                // Confirm the remaining script is safely parseable, without
                // executing it. An ambiguous remainder is left untouched.
                configureLauncher(block.removed,parse,true);
                next=block.removed;selective=true;
            } else if(action==='uninstall')next=saved;
            else if(receipt.settings===2)return note('Controller settings already configured; verified ownership retained.');
            else {
                // Upgrade a map-only receipt from alpha.1/alpha.2. Rebuild
                // from the exact pre-mod bytes, retain the original backup.
                next=configureLauncher(saved??Buffer.alloc(0),parse,userOverride);
                upgrading=true;
            }
        } else {
            if(action==='uninstall')return result;
            if(!original&&!userOverride)return warning('bin/launch.ps1 not found; configure map manually if supported.');
            if(saved)return warning('unregistered backup exists; preserved for manual review.');
            next=configureLauncher(original??Buffer.alloc(0),parse,userOverride);
            if(original&&next.equals(original))return note('Touchpad map mode already configured; no changes made.');
        }
    } catch(error) {
        return warning(String(error.message).split(/\r?\n/)[0]);
    }
    // Validate again immediately before commit, including absence of a new backup.
    result.verify=()=>{
        assertUnredirectedPaths([file,backup]);
        const now=readSafe(file), currentBackup=readSafe(backup);
        if((original?!now||!now.equals(original):now!==null)||(saved?!currentBackup||!currentBackup.equals(saved):currentBackup!==null))
            throw new Error('Launcher or backup changed while preparing setup. Try again.');
    };
    const stageBytes=(destination,bytes)=>{
        const stage=transaction.stage(destination);
        preparations.push(()=>fs.writeFileSync(stage,bytes,{flag:'wx'}));
        transaction.move(stage,destination,sha(bytes));
    };
    if(action==='uninstall') {
        transaction.move(file,transaction.hold(file),sha(original));
        if(next!==null)stageBytes(file,next);
        if(saved!==null)transaction.move(backup,transaction.hold(backup),sha(saved));
        result.receipt=undefined;
        return note(selective?'Removed radio controller settings from user.ps1; other user edits preserved.':userOverride?'Restored original user.ps1 controller settings.':'Restored original controller launcher.');
    }
    const block=userOverride?ownedBlock(next):null;
    const updatedReceipt={settings:2,patched:sha(next),...(block?{block:block.hash}:{})};
    if(upgrading){
        if(!next.equals(original)){
            transaction.move(file,transaction.hold(file),sha(original));
            stageBytes(file,next);
        }
        result.receipt={...receipt,...updatedReceipt};
        return note('Upgraded installer-owned controller settings; original backup retained.');
    }
    if(!original){
        stageBytes(file,next);
        result.receipt={created:true,...updatedReceipt};
        return note('Configured native Sony and touchpad map mode in new user.ps1.');
    }
    stageBytes(backup,original);
    transaction.move(file,transaction.hold(file),sha(original));
    stageBytes(file,next);
    result.receipt={original:sha(original),...updatedReceipt};
    return note(userOverride?'Configured native Sony and touchpad map mode in user.ps1; original settings backed up.':'Configured native Sony and touchpad map mode in bin/launch.ps1; original launcher backed up.');
}

// A newer runner advertises its persistent user hook in the actual launcher.
// Do not infer support just from a runner version, a stray user.ps1 or comments.
function supportsUserOverride(root) {
    try {
        const {file}=launcherPaths(root);
        assertUnredirectedPaths([file]);
        const bytes=readSafe(file);
        if(!bytes)return false;
        const text=bytes.toString('utf8').replace(/^\uFEFF/,'');
        return text.split(/\r?\n/).some(line=>!/^\s*#/.test(line)&&
            /(?:Join-Path|Test-Path|[\\/])[^#\r\n]*['"\\/]user\.ps1(?:['"\s]|$)/i.test(line));
    } catch {return false;}
}

export function planLauncherTouchpad(action,root,receipt,transaction,preparations,parse) {
    let legacy=receipt?.version===2?receipt.legacy:receipt;
    let user=receipt?.version===2?receipt.user:undefined;
    const plans=[];
    if(action==='uninstall'){
        if(legacy)plans.push(['legacy',planTouchpadFile(action,root,legacy,transaction,preparations,parse)]);
        if(user)plans.push(['user',planTouchpadFile(action,root,user,transaction,preparations,parse,true)]);
    } else if(supportsUserOverride(root)){
        // Keep older backup ownership intact even if a runner update replaced
        // bin/launch.ps1. Never restore obsolete runner bytes on update.
        plans.push(['user',planTouchpadFile(action,root,user,transaction,preparations,parse,true)]);
    } else {
        plans.push(['legacy',planTouchpadFile(action,root,legacy,transaction,preparations,parse)]);
    }
    for(const [kind,plan] of plans) {
        if(kind==='legacy')legacy=plan.receipt;else user=plan.receipt;
    }
    return {
        receipt:user?{version:2,legacy,user}:legacy,
        message:plans.map(([,plan])=>plan.message).join(''),
        verify(){for(const [,plan] of plans)plan.verify();}
    };
}
