[CmdletBinding()]
param(
    [string]$Port = 'COM3',
    [ValidateRange(5000, 159000)]
    [int]$SplitUs = 30000
)

$ErrorActionPreference = 'Stop'
$serial = [IO.Ports.SerialPort]::new($Port, 115200, 'None', 8, 'One')
$serial.Encoding = [Text.Encoding]::UTF8
$serial.ReadTimeout = 250
$serial.WriteTimeout = 1000
try {
    $serial.Open()
    $reply = ''
    for ($i = 0; $i -lt 7 -and $reply -notmatch 'AWAKE'; $i++) {
        $serial.Write('D')
        Start-Sleep -Milliseconds 120
        $reply += $serial.ReadExisting()
    }
    if ($reply -notmatch 'AWAKE') { throw "No AWAKE response on $Port." }

    Write-Host 'Start one learning capture on the remote and press the original remote once.'
    $summary = $null
    $gaps = [Collections.Generic.List[int]]::new()
    $timeout = [Diagnostics.Stopwatch]::StartNew()
    while ($timeout.Elapsed.TotalSeconds -lt 90) {
        try {
            $line = $serial.ReadLine().Trim()
        } catch [TimeoutException] {
            continue
        }
        if ($line -match '^IRLEARN result=(-\d+)$') {
            throw "Learning capture failed (result=$($Matches[1]))."
        }
        if ($line -match '^IRLEARN result=0 hz=(\d+) segments=(\d+) groups_est=\d+ split_us=\d+ gaps=(\d+) max_gap_us=(\d+)$') {
            $summary = @{
                CarrierHz = [int]$Matches[1]
                Segments = [int]$Matches[2]
                GapCount = [int]$Matches[3]
                LongestGapUs = [int]$Matches[4]
            }
            $gaps.Clear()
        } elseif ($summary -and $line -match '^IRGAP segment=\d+ us=(\d+)$') {
            $gaps.Add([int]$Matches[1])
        } elseif ($summary -and $line -eq 'IRLEARN END') {
            if ($gaps.Count -ne $summary.GapCount) { throw 'The serial gap report was incomplete.' }
            $splitGaps = @($gaps | Where-Object { $_ -ge $SplitUs })
            [pscustomobject]@{
                CarrierHz = $summary.CarrierHz
                Segments = $summary.Segments
                SplitThresholdUs = $SplitUs
                EstimatedFrameGroups = 1 + $splitGaps.Count
                FrameGroupGapsUs = $splitGaps
                AllGapsFrom5000Us = $gaps.ToArray()
                LongestGapUs = $summary.LongestGapUs
            }
            return
        }
    }
    throw 'No complete learning report within 90 seconds.'
} finally {
    if ($serial.IsOpen) {
        try { $serial.Write('N') } finally { $serial.Dispose() }
    } else {
        $serial.Dispose()
    }
}
