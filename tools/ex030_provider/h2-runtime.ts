// 只消费原持有者传递的已核摘要；离线构建器不产生任何许可。
function h2RuntimePolicy(root: string, env: NodeJS.ProcessEnv, load: (file: string, hash: string) => string) {
  const probe = env.EX030_PROBE_ONLY === '1'
  const shared = ['EX030_READ','EX030_ROOT']
  const names = shared.concat(probe ? ['EX030_PROBE_ONLY'] :
    ['EX030_H2','EX030_TARGET_PID','EX030_TARGET_BIRTH','EX030_H2_START','EX030_H2_ENTRY','EX030_H2_PLAN'])
  const keys = Object.keys(env).filter(k => /^EX030_/i.test(k))
  if (keys.length !== names.length || keys.some(k => !names.includes(k)) ||
      env.EX030_READ !== '1' || env.EX030_ROOT !== root) throw new Error('非单一 H2 运行环境')
  if (probe) return
  const name = root.slice(-38)
  const pid = env.EX030_TARGET_PID
  const birth = env.EX030_TARGET_BIRTH
  const entry = env.EX030_H2_ENTRY
  const plan = env.EX030_H2_PLAN
  const start = env.EX030_H2_START
  if (!/^ex030-[0-9a-f]{32}$/.test(name) || join(@ROOT@,name) !== root || env.EX030_H2 !== 'unified' ||
      !pid || !/^[1-9]\d{0,8}$/.test(pid) || !birth || !/^[1-9]\d{15,18}$/.test(birth) ||
      !start || !/^[1-9]\d{0,17}$/.test(start) || !entry || !plan || ![entry,plan].every(k => /^[a-f0-9]{64}$/.test(k))) {
    throw new Error('缺原持有者的 H2 交接')
  }
  const slot = join(@BASE@,name)
  const raw = load(join(slot,'entry-consumed.json'),entry)
  const value = JSON.parse(raw)
  const expected = {birth,handle:value.handle,holder:value.holder,holder_birth:value.holder_birth,
    image:'@IMAGE@',mode:'--external-h2',nonce:name.slice(6),pid,slot:slot.replaceAll('\\','/'),start}
  if (raw !== JSON.stringify(expected) || ![value.handle,value.holder,value.holder_birth].every(
        k => typeof k==='string' && /^[1-9]\d{0,18}$/.test(k)) || value.holder===pid || BigInt(value.holder_birth)>BigInt(birth)) {
    throw new Error('非本槽原始可见入口回执')
  }
  const grant = JSON.parse(load(slot+'.plan.json',plan))
  if (grant.scope!=='h2-external-once' || grant.name!==name || grant.start!==start || grant.candidate!=='@PIN@' ||
      grant.target!==expected.image || grant.dispatch_allowed!==true || grant.scenario!=='H2') {
    throw new Error('运行时与同批 H2 计划不符')
  }
}

function h2ReadBound(path: string, expected: string) {
  const info = lstatSync(path)
  if (!info.isFile() || info.nlink!==1 || realpathSync.native(path)!==path || info.size<2 || info.size>1048576) {
    throw new Error('交接文件类型或路径异常')
  }
  const data = readFileSync(path)
  if (info.size!==data.length || createHash('sha256').update(data).digest('hex')!==expected) throw new Error('原持有者声明变化')
  return data.toString('utf8')
}
