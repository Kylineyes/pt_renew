// 固定两份 CLI 的静态差异核对。只解析文本，不加载或执行待验 CLI。
const fs = require('node:fs')
const assert = require('node:assert/strict')
const modules = '../../build/pve30/src/node_modules/'
const acorn = require(modules + 'acorn/dist/acorn.js')
const scope = require(modules + 'eslint-scope/dist/eslint-scope.cjs')
const [left, right] = process.argv.slice(2).map(path => fs.readFileSync(path, 'utf8'))
assert.equal(left.length, right.length)
const changes = new Map()

function bindings(text, other) {
  const tree = acorn.parse(text, { ecmaVersion:'latest', ranges:true, allowReturnOutsideFunction:true })
  const scopes = scope.analyze(tree, {ecmaVersion:2024, sourceType:'script', nodejsScope:true})
  const table = new Map()
  for (const s of scopes.scopes) {
    for (const v of s.variables) {
      const ids = v.identifiers.map(id => id.start)
      for (const node of [...v.identifiers, ...v.references.map(ref => ref.identifier)]) {
        if (node.name === other.slice(node.start, node.end)) continue
        assert(ids.length && !s.dynamic)
        table.set(node.start, [node.end, ...ids])
      }
    }
  }
  return table
}

const old = bindings(left, right)
assert.deepEqual(old, bindings(right, left))
let at = 0
for (const [start, [end]] of [...old].sort(([a],[b]) => a-b)) {
  assert.equal(left.slice(at,start),right.slice(at,start))
  const x = left.slice(start,end), y = right.slice(start,end)
  assert.equal(x.replace(/[46]/g, d => d==='4'?'6':'4'),y)
  if (changes.has(x)) assert.equal(changes.get(x), y)
  changes.set(x,y)
  at=end
}
assert.equal(left.slice(at),right.slice(at))
assert.equal(old.size,1299)
assert.equal(changes.size,464)
assert.equal(new Set(changes.values()).size,464)
console.log('1299/464')
