param([string]$Port='COM5',[string]$OpenOCD='openocd',[string]$Image=(Join-Path $PSScriptRoot 'build/remote.bin'))
$ErrorActionPreference='Stop'
$bytes=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Image).Path)
if ($bytes.Length -gt 65536 -or [BitConverter]::ToUInt32($bytes,0) -ne 0x20002000) {throw 'Invalid F051 image'}
$work=Join-Path ([IO.Path]::GetTempPath()) ('ac-install-'+[guid]::NewGuid())
New-Item -ItemType Directory -Path $work | Out-Null
Copy-Item -LiteralPath $Image -Destination (Join-Path $work 'remote.bin')
$serial=[IO.Ports.SerialPort]::new($Port,115200,[IO.Ports.Parity]::None,8,[IO.Ports.StopBits]::One)
Push-Location -LiteralPath $work
try {
 $serial.Open()
 # Repeated read-only requests wake the application through the UART RX EXTI.
 for($i=0;$i -lt 7;$i++){ $serial.Write('D');Start-Sleep -Milliseconds 110 }
 $null=$serial.ReadExisting()
 & $OpenOCD -f interface/stlink.cfg -f target/stm32f0x.cfg -c 'adapter speed 100; gdb port disabled; tcl port disabled; telnet port disabled; init; reset halt; adapter speed 100; flash write_image erase remote.bin 0x08000000 bin; verify_image remote.bin 0x08000000 bin; reset run; shutdown' *> install.log
 if($LASTEXITCODE){throw (Get-Content install.log -Raw)}
 Start-Sleep -Milliseconds 1200
 $serial.Write('D');Start-Sleep -Milliseconds 200
 $serial.Write('P');Start-Sleep -Milliseconds 180
 $serial.Write('V');Start-Sleep -Milliseconds 180
 $result=$serial.ReadExisting()
 $result | Set-Content -Encoding utf8 boot.log
 if($result -notmatch 'AC-F051/1\.3-IR3 dev=' -or $result -notmatch 'JEDEC=C84014'){throw "Boot check failed: $result"}
 $serial.Write('N');$result
 "Verified image and application. Logs in $work"
} finally {$serial.Dispose();Pop-Location}
