const fs = require('fs');
const path = require('path');

const srcPath = path.resolve(__dirname, '..', '..', '..', 'design', 'desktop', 'app.js');
const src = fs.readFileSync(srcPath, 'utf8');
function makeLyrics(prefix, texts, times) {
  return texts.map((text, i) => ({ id: prefix + '-' + (i + 1), t: times ? times[i] : 14 + i * 16, text }));
}
const trStart = src.indexOf('const TRACK_SEED = [');
const plStart = src.indexOf('const PLAYLIST_SEED = [');
const slStart = src.indexOf('const SORT_LABELS');
if (trStart < 0 || plStart < 0 || slStart < 0) throw new Error('seed markers not found');
const tracks = new Function('makeLyrics', src.slice(trStart, plStart) + '\nreturn TRACK_SEED;')(makeLyrics);
const playlists = new Function(src.slice(plStart, slStart) + '\nreturn PLAYLIST_SEED;')();
const out = { tracks, playlists };
fs.writeFileSync(path.join(__dirname, 'seed.json'), JSON.stringify(out, null, 2));
console.log('tracks', tracks.length, 'playlists', playlists.length);
