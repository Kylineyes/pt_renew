// 独立 P2 构建：先加载 CLI 模块，未接收完整参数时不得查询、建连接或发输入。
async function p2Arguments(): Promise<string[]> {
  const args = process.argv.slice(2)
  if (args[0] !== '--p2-once') return args
  if (args.length !== 1 || process.stdin.isTTY || process.env.EX030_PROBE_ONLY ||
      process.env.EX030_ROOT !== process.cwd() || process.env.EX030_READ !== '1') {
    throw new Error('不是一次性校准进程')
  }
  await loadRuntimeClientClass()
  process.stdout.write('p2-ready:no-query\n')
  let line = ''
  for await (const chunk of process.stdin) {
    line += chunk.toString('utf8')
    if (line.length > 512) throw new Error('校准参数过长')
  }
  const argv = JSON.parse(line)
  if (!Array.isArray(argv) || !argv.every(v => typeof v === 'string') || JSON.stringify(argv) !== line ||
      argv[0] !== 'computer' || argv[2] !== '--environment' || argv[3] !== 'local' || argv[4] !== '--app' ||
      argv[5] !== 'pid:'+process.env.EX030_TARGET_PID || !/^pid:[1-9][0-9]{0,8}$/.test(argv[5]) ||
      argv[6] !== '--window-id' || !/^[1-9][0-9]*$/.test(argv[7]) || argv[8] !== '--no-screenshot' || argv[9] !== '--json') {
    throw new Error('目标参数不符')
  }
  if (argv[1] === 'get-app-state' && argv.length === 10) return argv
  if (argv[10] === '--full-tree' && argv[1] === 'click' && process.env.EX030_SELECT === 'select-ft-once' &&
      argv[11] === '--x' && /^[1-9][0-9]*$/.test(argv[12]) && argv[13] === '--y' && /^[1-9][0-9]*$/.test(argv[14]) &&
      JSON.stringify(argv.slice(15)) === '["--mouse-button","left","--click-count","1"]') return argv
  if (argv[10] === '--full-tree' && argv[1] === 'press-key' && process.env.EX030_KEYS === 'm-t-tab' &&
      argv[11] === '--key' && ['m','t','tab'].includes(argv[12]) && argv.length === 13) return argv
  throw new Error('不是限定的首次选线或键盘参数')
}
