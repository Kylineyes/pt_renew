// 插入独立只读版的三个模块；仅记录本槽收发，不保存鉴权请求正文。
import { createHash as readHash } from 'node:crypto'
import { readFileSync as readBytes, writeFileSync as saveBytes, realpathSync as actualPath } from 'node:fs'
import { join as readJoin } from 'node:path'

let readCounter: (() => number) | undefined
function readTick(): number {
  if (!readCounter) {
    const path = readJoin(process.cwd(), 'bin', 'read-clock.node')
    if (process.env.EX030_ROOT !== process.cwd() || actualPath.native(path) !== path ||
        readHash('sha256').update(readBytes(path)).digest('hex') !== '@@CLOCK@@') {
      throw new Error('只读时钟不符')
    }
    readCounter = require(path) as () => number
  }
  return readCounter()
}
function readSave(name: string, value: string): void {
  if (process.env.EX030_ROOT !== process.cwd()) throw new Error('只读记录根不符')
  saveBytes(readJoin(process.cwd(), 'trace', name), value, {flag: 'wx'})
}
