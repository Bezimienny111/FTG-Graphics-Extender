const fs = require('fs');
const path = require('path');
const compiler = require(process.argv[2] || '@webgpu/glslang')();
const source = name => fs.readFileSync(path.join(__dirname, '../ExtendedFeatures', name), 'utf8');
const shader = source('map.comp').replace('#include "map_light.inc"', source('map_light.inc'));
const words = compiler.compileGLSL(shader, 'compute');
fs.writeFileSync('ftgCompute.h', 'static constexpr unsigned int ftgCompute[] = {\n' +
    Array.from(words, (word, i) => (i % 12 ? '' : '\n') + word + 'u').join(',') + '\n};\n');
