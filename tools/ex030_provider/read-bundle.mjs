// 只在本次构建进程内替换已复核的源码输入，保留原打包器和原生预检。
import { readFileSync } from 'node:fs'
import { join, relative, sep } from 'node:path'
import { pathToFileURL } from 'node:url'

const dir = join(process.cwd(), 'config/scripts/orcad-distribution/server-bundle')
const file = name => pathToFileURL(join(dir, name)).href
const { ORCAD_BUNDLE_PLUGINS } = await import(file('orcad-entry-build.mjs'))
const edits = JSON.parse(readFileSync(process.argv[2], 'utf8'))
const pending = new Set(Object.keys(edits))
ORCAD_BUNDLE_PLUGINS.unshift({
  name: 'ex030-read-only',
  setup(build) {
    build.onLoad({filter: /[\\/]src[\\/](main|cli)[\\/].*\.ts$/}, ({path}) => {
      const key = relative(process.cwd(),path).split(sep).join('/')
      if (!Object.hasOwn(edits,key)) return
      pending.delete(key)
      return {contents: edits[key], loader: 'ts'}
    })
  }
})
await import(file('build-orcad.mjs'))
if (pending.size) throw new Error('未使用的只读覆盖：' + [...pending].join(','))
