# 仅在握手前初始化纯内存路径。没有目标参数、窗口、焦点、真实取图或任何动作。
function Initialize-TransitionMemory {
    $bitmap = [System.Drawing.Bitmap]::new(8,8,[System.Drawing.Imaging.PixelFormat]::Format32bppRgb)
    try {
        $bitmap.SetPixel(1,1,[System.Drawing.Color]::White)
        $frame = New-OrcaFrame 0 0 8 8
        $payload = Encode-ContinuationPng $bitmap $frame
        if ($payload.format -cne 'png' -or $payload.width -ne 8 -or $payload.height -ne 8 -or
            !$payload.base64.StartsWith('iVBORw0KGgo')) { throw '内存 PNG 自检失败' }
        $sha = [Security.Cryptography.SHA256]::Create()
        try {
            $bytes = [Convert]::FromBase64String($payload.base64)
            if ($sha.ComputeHash($bytes).Length -ne 32) { throw '内存摘要自检失败' }
        } finally { $sha.Dispose() }
    } finally { $bitmap.Dispose() }
    $sample = ConvertFrom-Json -InputObject '{"width":8,"height":8,"ids":[1,2]}'
    if ((@($sample.PSObject.Properties.Name | Sort-Object) -join ',') -cne 'height,ids,width' -or
        !(Test-OrcaSameRuntimeId $sample.ids ([int[]]@(1,2)))) { throw '内存字段自检失败' }
}

# 仅预编译受限的托管方法，不执行方法体，不创建任何窗口或 UIA 对象。
function Initialize-TransitionCode {
    foreach ($method in @([Ex030Node].GetMethod('Capture'),[Ex030KeyGuard].GetMethod('TransitionThread'),
                          [OrcaDesktopWin32].GetMethod('CaptureWindow'))) {
        if (!$method -or !$method.IsStatic -or !$method.GetMethodBody()) { throw '缺少转场托管方法' }
        [Runtime.CompilerServices.RuntimeHelpers]::PrepareMethod($method.MethodHandle)
    }
    Initialize-TransitionMemory
}
Initialize-TransitionCode
