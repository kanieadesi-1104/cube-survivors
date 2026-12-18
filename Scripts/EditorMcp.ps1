# Dot-source in a local PowerShell session to access the editor for this checkout.
param([Parameter(Mandatory)][ValidateRange(1,65535)][int]$Port)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = (Get-Item -LiteralPath (Join-Path $root 'UE5_RogueliteDemo.uproject')).FullName
$endpoint = "http://127.0.0.1:$Port/mcp"
$owner = (Get-NetTCPConnection -LocalAddress 127.0.0.1 -LocalPort $Port -State Listen |
    Select-Object -First 1 -ExpandProperty OwningProcess)
$editor = Get-CimInstance Win32_Process -Filter "ProcessId = $owner"
if ($editor.Name -ne 'UnrealEditor.exe' -or $editor.CommandLine -notlike "*$project*") {
    throw "The MCP listener is not the editor for $project."
}

$headers = @{ Accept = 'application/json, text/event-stream' }
$script:requestId = 0
function Invoke-UeRpc([string]$Method, [hashtable]$Parameters, [switch]$Notification) {
    $body = @{ jsonrpc = '2.0'; method = $Method }
    if ($null -ne $Parameters) { $body.params = $Parameters }
    if (!$Notification) { $body.id = ++$script:requestId }
    $reply = Invoke-WebRequest -Uri $endpoint -Method Post -ContentType 'application/json' -UseBasicParsing `
        -Headers $headers -Body ($body | ConvertTo-Json -Depth 12 -Compress) -TimeoutSec 60
    $session = $reply.Headers['Mcp-Session-Id']
    if ($session) { $headers['Mcp-Session-Id'] = ($session | Select-Object -First 1) }
    if ($Notification) { return }
    $rpc = $reply.Content | ConvertFrom-Json
    if ($rpc.error) { throw "$Method failed: $($rpc.error.message)" }
    if ($rpc.result.isError) { throw "$Method failed: $($rpc.result.content.text)" }
    return $rpc.result
}
function Invoke-UeTool([string]$Toolset, [string]$Tool, [hashtable]$Arguments) {
    $argsForEditor = @{ toolset_name = $Toolset; tool_name = $Tool; arguments = $Arguments }
    $result = Invoke-UeRpc 'tools/call' @{ name = 'call_tool'; arguments = $argsForEditor }
    return ($result.content[0].text | ConvertFrom-Json).returnValue
}

$hello = Invoke-UeRpc 'initialize' @{
    protocolVersion = '2025-06-18'; capabilities = @{}
    clientInfo = @{ name = 'RogueliteDeveloper'; version = '1.0' }
}
$headers['MCP-Protocol-Version'] = $hello.protocolVersion
Invoke-UeRpc 'notifications/initialized' -Notification
$toolNames = @((Invoke-UeRpc 'tools/list' @{}).tools | ForEach-Object name)
if ('call_tool' -notin $toolNames) { throw 'The connected editor did not advertise call_tool.' }

$listing = Invoke-UeRpc 'tools/call' @{ name = 'list_toolsets'; arguments = @{} }
