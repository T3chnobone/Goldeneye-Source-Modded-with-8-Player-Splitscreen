# Used by the web setup: gets the newest mod files and unpacks them for the installer.
#   -Repo   owner/name of the GitHub repository: setup asks GitHub for its latest release
#           and downloads that release's GES-SplitScreenMod.zip
#   -Url    fallback zip address, used if the GitHub API can't be reached (rate limit, proxy)
#   -Local  a zip next to the setup exe (offline install); used instead of downloading when present
#   -Out    folder to unpack into; writes filelist.txt (one relative path per line) next to it
param([string]$Repo, [string]$Url, [string]$Local, [string]$Out)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
try {
  [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
  $parent = Split-Path -Parent $Out
  $zip = Join-Path $parent 'mod.zip'
  if ($Local -and (Test-Path -LiteralPath $Local)) {
    Write-Output "Using $Local"
    Copy-Item -LiteralPath $Local -Destination $zip -Force
  } else {
    # Ask GitHub which release is the latest, and take its zip and checksum from it
    $zipName = Split-Path -Leaf $Url
    $sumUrl = "$Url.sha256"
    if ($Repo) {
      try {
        $rel = Invoke-RestMethod -UseBasicParsing -Uri "https://api.github.com/repos/$Repo/releases/latest" `
          -Headers @{ 'User-Agent' = 'GES-SplitScreenMod-Setup'; 'Accept' = 'application/vnd.github+json' }
        $asset = $rel.assets | Where-Object { $_.name -eq $zipName } | Select-Object -First 1
        if (-not $asset) { Write-Output "The latest release ($($rel.tag_name)) has no $zipName"; exit 6 }
        $Url = $asset.browser_download_url
        $sumAsset = $rel.assets | Where-Object { $_.name -eq "$zipName.sha256" } | Select-Object -First 1
        $sumUrl = if ($sumAsset) { $sumAsset.browser_download_url } else { $null }
        Write-Output "Latest release: $($rel.tag_name) ($($rel.name))"
        Set-Content -LiteralPath (Join-Path $parent 'release_tag.txt') -Value $rel.tag_name -Encoding ASCII
      } catch [System.Net.WebException] {
        Write-Output "Couldn't ask GitHub for the latest release ($($_.Exception.Message)); using $Url"
      }
    }
    Write-Output "Downloading $Url"
    Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $zip
    # Check it against the published SHA-256 when the release has one
    try {
      if (-not $sumUrl) { throw [System.Net.WebException]::new('no checksum asset') }
      $sum = (Invoke-WebRequest -UseBasicParsing -Uri $sumUrl).Content
      if ($sum -is [byte[]]) { $sum = [Text.Encoding]::ASCII.GetString($sum) }
      $want = ($sum.Trim() -split '\s+')[0].ToLower()
      $have = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLower()
      if ($want -and $want -ne $have) { Write-Output "Checksum mismatch"; exit 3 }
      Write-Output "Checksum OK"
    } catch [System.Net.WebException] { Write-Output "No checksum published" }
  }
  if (Test-Path -LiteralPath $Out) { Remove-Item -LiteralPath $Out -Recurse -Force }
  Expand-Archive -LiteralPath $zip -DestinationPath $Out -Force
  if (-not (Test-Path -LiteralPath (Join-Path $Out 'bin\client.dll'))) { Write-Output "The download doesn't contain bin\client.dll"; exit 4 }
  # Paths relative to $Out. .NET keeps the folder exactly as passed in; Get-ChildItem would
  # expand a short (8.3) temp path like C:\Users\ABCDEF~1 to the long name, and cutting a
  # fixed length off those paths gave wrong names (nothing got backed up).
  $root = $Out.TrimEnd('\')
  [IO.Directory]::EnumerateFiles($root, '*', [IO.SearchOption]::AllDirectories) |
    ForEach-Object { $_.Substring($root.Length + 1) } |
    Set-Content -LiteralPath (Join-Path $parent 'filelist.txt') -Encoding ASCII
  exit 0
} catch {
  Write-Output $_.Exception.Message
  exit 2
}
