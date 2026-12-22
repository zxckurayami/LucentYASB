// Run node scripts/icons.cjs after npm install --no-save --no-package-lock sharp@0.35.6
const sharp = require('sharp')
const fs = require('node:fs')
const path = require('node:path')
const dir = path.join(__dirname, '..', 'logo')
fs.mkdirSync(path.join(dir, 'icons'), {recursive:true})
const svg = fs.readFileSync(path.join(dir, 'LucentYASB.svg'))

function encodeIco(frames) {
  const header = Buffer.alloc(6 + 16 * frames.length)
  header.writeUInt16LE(1, 2)
  header.writeUInt16LE(frames.length, 4)
  let offset = header.length
  frames.forEach(({size, image}, i) => {
    const p = 6 + 16 * i
    header[p] = header[p+1] = size & 255
    header.writeUInt16LE(1, p+4)
    header.writeUInt16LE(32, p+6)
    header.writeUInt32LE(image.length, p+8)
    header.writeUInt32LE(offset, p+12)
    offset += image.length
  })
  return Buffer.concat([header, ...frames.map(f => f.image)])
}

async function buildIcons() {
  const frames = []
  for (const size of [16, 24, 32, 48, 64, 128, 256, 512, 1024, 2048]) {
    // Match KuroLauncher's SVG rasterization and corner antialiasing at every size.
    const image = await sharp(svg).resize(size, size).png({compressionLevel: 9}).toBuffer()
    if (size <= 256) frames.push({size, image})
    const name = size === 2048 ? 'LucentYASB.png' : 'icons/' + size + '.png'
    fs.writeFileSync(path.join(dir, name), image)
  }
  fs.writeFileSync(path.join(dir, 'LucentYASB.ico'), encodeIco(frames))
}

buildIcons().catch(error => {
  console.error(error)
  process.exitCode = 1
})
