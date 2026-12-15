# 直接复用原放弃框的两条谓词和唯一性检查；返回本次对象，不保存索引或运行标识。
function Select-H2DiscardPair($s,$contract) {
@FILTER@    @{cancel=$cancel[0]; drop=$drop[0]}
}

# 只提前执行请求字段解析与合成对象筛选。沿用原有的 PNG 初始化，不构造窗口或访问桌面。
function Initialize-H2ImageMemory {
    $request = Get-OrcaScreenshotRequest ([pscustomobject]@{})
    $button = 'QApplication.discardChangesDialog.qt_msgbox_buttonbox.QPushButton'
    $cancel = [pscustomobject]@{className='QPushButton'; name='取消'; automationId=$button;
        isDisabled=$false; runtimeId=[int[]]@(1,2)}
    $drop = [pscustomobject]@{className='QPushButton'; name='放弃更改'; automationId=$button;
        isDisabled=$false; runtimeId=[int[]]@(1,3); actions=@('Invoke')}
    $sample = [pscustomobject]@{elements=@([pscustomobject]@{className='QMessageBox'},
        [pscustomobject]@{className='QLabel'},$cancel,$drop)}
    $pair = Select-H2DiscardPair $sample @{button=$button}
    if ($request.format -cne 'png' -or $null -ne $request.maxScale -or $null -ne $request.maxEdge -or
        ![object]::ReferenceEquals($pair.cancel,$cancel) -or ![object]::ReferenceEquals($pair.drop,$drop)) {
        throw '首图请求或按钮内存自检失败'
    }
}
