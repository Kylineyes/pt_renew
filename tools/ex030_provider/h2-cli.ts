// 使用与 RPC 和提供方相同的动作表。只准本帧的命令；不推断焦点、窗口或元素。
function h2Args(argv: string[], n: number): boolean {
  const step = h2Frames[n-1]
  if (!step || n < 2 || !h2Mode() || !Number.isInteger(n)) return false
  const positive = (v: string) => /^[1-9][0-9]*$/.test(v) && h2Integer(Number(v))
  const args = ['computer',step.tool.replaceAll('_','-'),'--environment','local','--app',
    'pid:'+process.env.EX030_TARGET_PID,'--window-id',argv[7]]
  if (!positive(argv[7])) return false
  if (!step.image) args.push('--no-screenshot')
  args.push('--json')
  if (step.tool !== 'get_app_state') {
    args.push('--full-tree')
    if (step.tool === 'press_key') args.push('--key',step.argument)
    else {
      if (!positive(argv[12])) return false
      if (n === 3) {
        if (!positive(argv[14])) return false
        args.push('--x',argv[12],'--y',argv[14])
      } else args.push('--element-index',argv[12])
      if (step.tool === 'set_value') args.push('--value',step.argument)
      else args.push('--mouse-button','left','--click-count','1')
    }
  }
  return JSON.stringify(args) === JSON.stringify(argv)
}
