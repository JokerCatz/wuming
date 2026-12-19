// UI text in English, 繁體中文 and 简体中文. The language follows the browser; the selector in the header overrides it.
const LANGS = { en: 'English', 'zh-Hant': '繁體中文', 'zh-Hans': '简体中文' };
function pickLang(tags, saved) {
  if (saved in LANGS) return saved;
  for (const tag of tags) {
    const t = String(tag).toLowerCase();
    if (/^zh-(tw|hk|mo|hant)/.test(t) && !/hans|cn|sg/.test(t)) return 'zh-Hant';
    if (t.startsWith('zh')) return 'zh-Hans';
    if (t.startsWith('en')) return 'en';
  }
  return 'en';
}
const TEXT = {
  en: {
    songs: 'Songs', instruments: 'Instruments',
    polishNote: "Ours, not part of the D-Lev: centring makes the main note solid; the long tail is a very light, long reverb.",
    polishOn: 'wuming effects: ', on: 'on', off: 'off',
    hint: 'Hold and drag the area above: left–right = pitch, up–down = volume, let go to stop. Vibrato you make yourself by wobbling sideways. Several fingers work together, up to five voices.',
    hint2: "Headphones recommended; phone speakers can't reproduce this tone. No sound? Check the silent switch and media volume.",
    credit: 'Ave verum corpus score: Klaus Rettinghaus / <a href="https://www.mutopiaproject.org" style="color:inherit">Mutopia Project</a>, CC BY 4.0.',
    gate: '▶ Tap to play ', sharedCurve: 'Shared performance', sharedSong: 'Shared melody',
    errAudio: 'Could not start audio: ', errPreset: 'Cannot load preset ', errSong: 'Cannot load ',
    errLink: 'Cannot open this link: ', errLinkBad: 'The score in the link is incomplete or too long',
    errNewer: 'This link is newer than this page, or incomplete', errBig: 'The link carries too much data',
    s_odd_db: 'Odd harmonics', s_even_db: 'Even harmonics', s_tilt_db: 'Brightness', s_breath: 'Breath',
    s_rev_time: 'Reverb length', s_rev_wet: 'Reverb wet', s_vib_depth: 'Song vibrato', s_glide_ms: 'Song glide',
    s_echo_on: 'Echo', s_master: 'Master', s_center: 'Centring', s_tail_wet: 'Long tail', s_tail_time: 'Tail length',
    p_01_eyck_dlev: 'Wuming', p_10_eyck_plain: 'Wuming (original)', p_02_eyck_dry: 'Dry', p_03_eyck_echo: 'Echo',
    p_04_cello_ish: 'Cello', p_09_violin: 'Violin', p_05_voice_ish: 'Voice', p_07_clarinet: 'Clarinet',
    p_06_flute_ish: 'Flute', p_08_musical_saw: 'Musical saw',
    g_09_bang_chhun_hong: 'Bang-chhun-hong', g_10_u_ia_hue: 'U-ia-hue', g_08_ave_verum: 'Ave verum corpus',
    g_07_shchedryk_arr: 'Shchedryk · arr.', g_02_swan: 'Swan', g_03_vocalise: 'Vocalise', g_04_going_home: 'Going Home',
  },
  'zh-Hant': {
    songs: '歌', instruments: '樂器',
    polishNote: 'D-Lev 沒有、我們自己加的：置中讓主音扎實，長尾巴是很輕的長殘響。',
    polishOn: 'wuming 效果器：', on: '開', off: '關',
    hint: '按住上面的區域拖拉：左右 = 音高，上下 = 音量，放開收音。vibrato 要自己左右晃出來。可以多指一起按，最多五個聲部。',
    hint2: '建議戴耳機；手機喇叭放不太出這個音色。沒聲音的話檢查靜音鍵和媒體音量。',
    credit: 'Ave verum corpus 譜：Klaus Rettinghaus / <a href="https://www.mutopiaproject.org" style="color:inherit">Mutopia Project</a>，CC BY 4.0。',
    gate: '▶ 點一下播放 ', sharedCurve: '分享的演奏', sharedSong: '分享的旋律',
    errAudio: '無法啟動音訊：', errPreset: '讀不到 template ', errSong: '讀不到 ',
    errLink: '打不開這條連結：', errLinkBad: '連結裡的譜不完整或太長',
    errNewer: '這條連結的格式比這個頁面新，或是不完整', errBig: '連結內容太大',
    s_odd_db: '奇次諧波', s_even_db: '偶次諧波', s_tilt_db: '亮度', s_breath: '呼吸',
    s_rev_time: '殘響長度', s_rev_wet: '殘響濕度', s_vib_depth: '歌 vibrato', s_glide_ms: '歌 滑音',
    s_echo_on: 'Echo', s_master: '總音量', s_center: '置中', s_tail_wet: '長尾巴', s_tail_time: '尾巴長度',
    p_01_eyck_dlev: '嗚鳴', p_10_eyck_plain: '嗚鳴 原版', p_02_eyck_dry: '全乾', p_03_eyck_echo: 'Echo',
    p_04_cello_ish: '大提琴', p_09_violin: '小提琴', p_05_voice_ish: '人聲', p_07_clarinet: '單簧管',
    p_06_flute_ish: '笛', p_08_musical_saw: '鋸琴',
    g_09_bang_chhun_hong: '望春風', g_10_u_ia_hue: '雨夜花', g_08_ave_verum: 'Ave verum corpus',
    g_07_shchedryk_arr: 'Shchedryk · 編曲', g_02_swan: '天鵝', g_03_vocalise: 'Vocalise', g_04_going_home: '念故鄉',
  },
  'zh-Hans': {
    songs: '歌', instruments: '乐器',
    polishNote: 'D-Lev 没有、我们自己加的：置中让主音扎实，长尾巴是很轻的长混响。',
    polishOn: 'wuming 效果器：', on: '开', off: '关',
    hint: '按住上面的区域拖拽：左右 = 音高，上下 = 音量，松开收音。vibrato 要自己左右晃出来。可以多指一起按，最多五个声部。',
    hint2: '建议戴耳机；手机喇叭放不太出这个音色。没声音的话检查静音键和媒体音量。',
    credit: 'Ave verum corpus 谱：Klaus Rettinghaus / <a href="https://www.mutopiaproject.org" style="color:inherit">Mutopia Project</a>，CC BY 4.0。',
    gate: '▶ 点一下播放 ', sharedCurve: '分享的演奏', sharedSong: '分享的旋律',
    errAudio: '无法启动音频：', errPreset: '读不到 template ', errSong: '读不到 ',
    errLink: '打不开这条链接：', errLinkBad: '链接里的谱不完整或太长',
    errNewer: '这条链接的格式比这个页面新，或是不完整', errBig: '链接内容太大',
    s_odd_db: '奇次谐波', s_even_db: '偶次谐波', s_tilt_db: '亮度', s_breath: '呼吸',
    s_rev_time: '混响长度', s_rev_wet: '混响湿度', s_vib_depth: '歌 vibrato', s_glide_ms: '歌 滑音',
    s_echo_on: 'Echo', s_master: '总音量', s_center: '置中', s_tail_wet: '长尾巴', s_tail_time: '尾巴长度',
    p_01_eyck_dlev: '呜鸣', p_10_eyck_plain: '呜鸣 原版', p_02_eyck_dry: '全干', p_03_eyck_echo: 'Echo',
    p_04_cello_ish: '大提琴', p_09_violin: '小提琴', p_05_voice_ish: '人声', p_07_clarinet: '单簧管',
    p_06_flute_ish: '笛', p_08_musical_saw: '锯琴',
    g_09_bang_chhun_hong: '望春风', g_10_u_ia_hue: '雨夜花', g_08_ave_verum: 'Ave verum corpus',
    g_07_shchedryk_arr: 'Shchedryk · 编曲', g_02_swan: '天鹅', g_03_vocalise: 'Vocalise', g_04_going_home: '念故乡',
  },
};
let LANG = 'en';
if (typeof navigator !== 'undefined') {
  let saved = null;
  try { saved = localStorage.getItem('wuming.lang'); } catch {}
  LANG = pickLang(navigator.languages?.length ? navigator.languages : [navigator.language || 'en'], saved);
}
// every language's text for a key, so a #link can name a song in any of them
const t = key => TEXT[LANG][key] ?? TEXT.en[key] ?? key;
const tAll = key => Object.values(TEXT).map(d => d[key]).filter(Boolean);
if (typeof module !== 'undefined') module.exports = { pickLang, TEXT, LANGS };
