#pragma once
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <stdexcept>

#ifndef OVERSCAN_MAX_YEAR
#define OVERSCAN_MAX_YEAR 2027
#endif
namespace updater {
inline std::wstring literal(const std::wstring& value) {
    std::wstring s=L"'";
    for(auto c:value){s+=c;if(c==L'\'')s+=c;}
    return s+L"'";
}
inline std::wstring encode(const std::wstring& value) {
    static constexpr wchar_t alphabet[]=L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    auto* bytes=reinterpret_cast<const unsigned char*>(value.data());
    size_t count=value.size()*sizeof(wchar_t);
    std::wstring result; result.reserve((count+2)/3*4);
    for(size_t i=0;i<count;i+=3) {
        unsigned n=(unsigned(bytes[i])<<16)|(i+1<count?unsigned(bytes[i+1])<<8:0)|(i+2<count?unsigned(bytes[i+2]):0);
        result+=alphabet[(n>>18)&63];result+=alphabet[(n>>12)&63];
        result+=i+1<count?alphabet[(n>>6)&63]:L'=';
        result+=i+2<count?alphabet[n&63]:L'=';
    }
    return result;
}
inline void launch(HWND parent,HINSTANCE plugin) {
    wchar_t dll[32768]{};
    DWORD len=GetModuleFileNameW(plugin,dll,32768);
    if(!len||len>=32768)throw std::runtime_error("Cannot locate installed plugin");
    std::wstring command=L"$dll="+literal(dll)+L";$maxPid="+std::to_wstring(GetCurrentProcessId())+L";$assetName='OverscanModifier-Max"+std::to_wstring(OVERSCAN_MAX_YEAR)+L".dlm';$current=[version]'0.1.15';$ErrorActionPreference='Stop';\n";
    command+=LR"PS(
Add-Type -AssemblyName System.Windows.Forms
function tell($message) { [void][Windows.Forms.MessageBox]::Show($message,'OverscanModifier') }
try {
  [Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
  $repo='javibravo-vfx/OverscanModifier-max'
  $headers=@{'User-Agent'='OverscanModifier-Updater';'Accept'='application/vnd.github+json'}
  $releases=Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases?per_page=30" -Headers $headers -TimeoutSec 15
  $choices=@(foreach($r in $releases) {
     if(-not $r.draft -and $r.tag_name -match '^v(\d+\.\d+\.\d+)$') {
        $v=[version]$Matches[1]
        $a=@($r.assets | Where-Object {$_.name -eq $assetName})
        if($a.Count -eq 1) { [pscustomobject]@{Version=$v;Tag=$r.tag_name;Asset=$a[0]} }
     }
  })
  $next=$choices | Sort-Object Version -Descending | Select-Object -First 1
  if(-not $next -or $next.Version -le $current){tell "You're running the latest available build ($current).";return}
  $asset=$next.Asset
  $url="https://github.com/$repo/releases/download/$($next.Tag)/$assetName"
  if($asset.browser_download_url -ne $url -or $asset.digest -notmatch '^sha256:([0-9a-fA-F]{64})$'){throw 'Release does not contain a verified SHA-256 digest.'}
  $hash=$Matches[1].ToUpperInvariant()
  if([Windows.Forms.MessageBox]::Show("Update $current to $($next.Version)? The updater downloads the verified plugin and installs it after you close 3ds Max. Save your work before closing. One previous copy will be kept.",'OverscanModifier','YesNo','Question') -ne 'Yes'){return}
  $cache=Join-Path ([IO.Path]::GetTempPath()) ('OverscanModifier-'+[guid]::NewGuid().ToString())
  [void](New-Item -ItemType Directory -Path $cache)
  $download=Join-Path $cache 'OverscanModifier.dlm'
  Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $download -TimeoutSec 60
  if((Get-FileHash -Algorithm SHA256 -LiteralPath $download).Hash -ne $hash){throw 'Download checksum mismatch.'}
  $folder=[IO.Path]::GetDirectoryName($dll)
  $worker=@'
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms
try {
  if(Get-Process -Id $maxPid -ErrorAction SilentlyContinue){Wait-Process -Id $maxPid}
  if((Get-FileHash -Algorithm SHA256 -LiteralPath $download).Hash -ne $hash){throw 'Downloaded file changed.'}
  $staging=$dll+'.new'
  $backup=$dll+'.bak'
  Copy-Item -LiteralPath $download -Destination $staging -Force
  if((Get-FileHash -Algorithm SHA256 -LiteralPath $staging).Hash -ne $hash){Remove-Item -LiteralPath $staging -Force;throw 'Staged checksum mismatch.'}
  [IO.File]::Replace($staging,$dll,$backup,$true)
  [void][Windows.Forms.MessageBox]::Show('Update installed. You can reopen 3ds Max.','OverscanModifier')
} catch {
  [void][Windows.Forms.MessageBox]::Show(('Update failed: '+$_.Exception.Message),'OverscanModifier')
} finally {
  Remove-Item -LiteralPath $download -Force -ErrorAction SilentlyContinue
  Remove-Item -LiteralPath ([IO.Path]::GetDirectoryName($download)) -ErrorAction SilentlyContinue
}
'@
  function quote($s){return "'"+$s.Replace("'","''")+"'"}
  $prefix='$dll='+(quote $dll)+';$download='+(quote $download)+';$hash='+(quote $hash)+';$maxPid='+$maxPid+";`n"
  $encoded=[Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes($prefix+$worker))
  $power=Join-Path $PSHOME 'powershell.exe'
  $args=@('-NoProfile','-NonInteractive','-WindowStyle','Hidden','-EncodedCommand',$encoded)
  $writable=$false
  $probe=Join-Path $folder ('overscan-write-'+[guid]::NewGuid().ToString()+'.tmp')
  try{[IO.File]::WriteAllText($probe,'');Remove-Item -LiteralPath $probe -Force;$writable=$true}catch{}
  if($writable){Start-Process -FilePath $power -ArgumentList $args -WindowStyle Hidden}
  else{Start-Process -FilePath $power -ArgumentList $args -Verb RunAs -WindowStyle Hidden}
  tell 'Update downloaded. Save your scene and close 3ds Max to finish installation.'
} catch {tell ('Update check failed: '+$_.Exception.Message)}
)PS";
    auto args=L"-NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand "+encode(command);
    wchar_t system[MAX_PATH]{};
    if(!GetSystemDirectoryW(system,MAX_PATH))throw std::runtime_error("Windows PowerShell unavailable");
    std::wstring exe=std::wstring(system)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    if(reinterpret_cast<INT_PTR>(ShellExecuteW(parent,L"open",exe.c_str(),args.c_str(),nullptr,SW_HIDE))<=32)
        throw std::runtime_error("Cannot start Windows updater");
}
}
