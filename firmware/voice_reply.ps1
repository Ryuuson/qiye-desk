$ErrorActionPreference = 'Stop'
$reader = New-Object System.IO.StreamReader([Console]::OpenStandardInput(), [Text.Encoding]::UTF8)
$text = $reader.ReadToEnd()
$speaker = New-Object -ComObject SAPI.SpVoice
$voice = Get-ChildItem 'HKLM:\SOFTWARE\Microsoft\Speech_OneCore\Voices\Tokens' |
    Where-Object { $_.PSChildName -match 'zhCN' } | Select-Object -First 1
if ($voice) {
    $token = New-Object -ComObject SAPI.SpObjectToken
    $token.SetId($voice.Name)
    $speaker.Voice = $token
}
$stream = New-Object -ComObject SAPI.SpMemoryStream
$format = New-Object -ComObject SAPI.SpAudioFormat
$format.Type = 4
$stream.Format = $format
$speaker.AudioOutputStream = $stream
$speaker.Rate = 2
$null = $speaker.Speak($text, 16)
$pcm = $stream.GetData()
[Console]::OpenStandardOutput().Write($pcm, 0, $pcm.Length)
