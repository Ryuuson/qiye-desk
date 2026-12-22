/* 栖页资源管理中心 · 前端逻辑（原生 JS，无外部依赖，离线可用）
 * 预览坐标全部来自服务端下发的 state.layout（layout.py），前端不另写数字。
 */
'use strict';

let state = JSON.parse(document.getElementById('bootstrap').textContent);
let selectedId = state.images.length ? state.images[0].id : null;
let albumIndex = 0;
let playing = false;
let playTimer = null;
let version = 0;
let previewMode = 'css';
let previewReminder = true;
let themeTimer = null;
let pendingTheme = null;
let cropDrag = null;
const inflight = new Set();          // 进行中的写操作，导出前先等它们落库

/* 角色动画 */
let petState = 'idle';
let petIndex = 0;
let petPlaying = true;
let petTimer = null;

const $ = (id) => document.getElementById(id);
const bust = (url) => `${url}${url.includes('?') ? '&' : '?'}v=${version}`;

function say(text, kind) {
  const box = $('globalMessage');
  box.textContent = text || '';
  box.className = `message ${kind || ''}`;
  if (text && kind === 'ok') setTimeout(() => { if (box.textContent === text) box.textContent = ''; }, 4000);
}

async function api(path, options) {
  const response = await fetch(path, options);
  let data = null;
  try { data = await response.json(); } catch (e) { /* 非 JSON */ }
  if (!response.ok || !data || data.ok === false) {
    const message = (data && data.error) || `请求失败（${response.status}）`;
    say(message, 'error');
    throw new Error(message);
  }
  return data;
}

const post = (path, payload) => api(path, {
  method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(payload || {}),
});

/* 跟踪写操作，导出前统一等待，避免「改了颜色立刻导出却用旧值」 */
function track(promise) {
  inflight.add(promise);
  promise.finally(() => inflight.delete(promise));
  return promise;
}

async function flushPending() {
  if (themeTimer) { clearTimeout(themeTimer); themeTimer = null; }
  if (pendingTheme) {
    const payload = pendingTheme; pendingTheme = null;
    applyState((await post('/api/theme', payload)).state);
  }
  await Promise.allSettled([...inflight]);
}

function invalidateExport() {
  $('downloadLink').classList.add('hidden');
  $('manifestView').classList.add('hidden');
  $('checkCommand').classList.add('hidden');
  $('exportInfo').textContent = '点击导出后，这里显示清单和自测命令。内容变化后旧结果会自动清除。';
}

function applyState(next) {
  state = next;
  version += 1;
  if (!state.images.some((item) => item.id === selectedId)) selectedId = state.images.length ? state.images[0].id : null;
  if (albumIndex >= state.images.length) albumIndex = Math.max(0, state.images.length - 1);
  invalidateExport();                 // 内容一变，旧下载链接与清单立即失效
  renderAll();
}

/* ---------- 主题派生色：与 layout.py 同一套整数运算 ---------- */
const hexRgb = (h) => [1, 3, 5].map((i) => parseInt(h.slice(i, i + 2), 16));
const rgbHex = (c) => '#' + c.map((v) => Math.max(0, Math.min(255, Math.round(v))).toString(16).padStart(2, '0')).join('').toUpperCase();
const mix = (ink, bg, w) => rgbHex(hexRgb(ink).map((a, i) => Math.floor((a * w + hexRgb(bg)[i] * (255 - w) + 127) / 255)));
const brightness = (h) => { const [r, g, b] = hexRgb(h); return (r * 77 + g * 151 + b * 28) >> 8; };

function localPalette(theme) {
  const bg = theme.background, ink = theme.foreground;
  return {
    background: bg, ink, signal: theme.accent,
    muted: mix(ink, bg, 184), surface: mix(ink, bg, 35), line: mix(ink, bg, 54),
    paper: brightness(bg) < 135 ? mix(ink, bg, 16) : '#FFFFFF',
    hero: '#242422', heroInk: '#FFFFFF', heroMuted: '#CDCDCD', ring: '#343434',
    industrial: '#E85D04', colon: '#FF8745', accent: ink, onAccent: bg,
  };
}

/* ---------- 图片列表 ---------- */
function renderList() {
  const list = $('imageList');
  list.innerHTML = '';
  $('emptyHint').classList.toggle('hidden', state.images.length > 0);
  state.images.forEach((item, index) => {
    const li = document.createElement('li');
    li.className = 'image-item' + (item.id === selectedId ? ' selected' : '');
    li.innerHTML = `
      <img src="${bust(item.imageUrl)}" alt="${item.name}">
      <div class="image-meta">
        <strong>${item.name}${item.isWallpaper ? '<span class="badge">壁纸</span>' : ''}</strong>
        <span>原图 ${item.width} × ${item.height} · 输出 images/${item.slug}.png${item.hasAlpha ? ' · 含透明区域' : ''}</span>
      </div>
      <div class="row-buttons">
        <button data-act="up" ${index === 0 ? 'disabled' : ''}>上移</button>
        <button data-act="down" ${index === state.images.length - 1 ? 'disabled' : ''}>下移</button>
        <button data-act="wall" ${item.isWallpaper ? 'disabled' : ''}>设为壁纸</button>
        <button data-act="remove">移除</button>
      </div>`;
    li.addEventListener('click', (event) => {
      const act = event.target.dataset && event.target.dataset.act;
      if (!act) { selectedId = item.id; renderAll(); return; }
      event.stopPropagation();
      handleRowAction(item, index, act);
    });
    list.appendChild(li);
  });
}

async function handleRowAction(item, index, act) {
  try {
    if (act === 'remove') {
      applyState((await track(api(`/api/images/${item.id}`, { method: 'DELETE' }))).state);
      say(`已移除 ${item.name}`, 'ok');
    } else if (act === 'wall') {
      applyState((await track(post(`/api/images/${item.id}/wallpaper`))).state);
      albumIndex = state.images.findIndex((x) => x.id === item.id);
      renderAlbum();
      say(`已把 ${item.name} 设为壁纸`, 'ok');
    } else {
      const ids = state.images.map((x) => x.id);
      const target = act === 'up' ? index - 1 : index + 1;
      [ids[index], ids[target]] = [ids[target], ids[index]];
      applyState((await track(post('/api/order', { ids }))).state);
    }
  } catch (e) { /* 已提示 */ }
}

/* ---------- 首页预览 ---------- */
function box(style, rect) {
  const [x, y, w, h] = rect;
  Object.assign(style, { left: `${x}px`, top: `${y}px`, width: `${w}px`, height: `${h}px` });
}
function el(className, styles, text) {
  const node = document.createElement('div');
  node.className = `abs ${className || ''}`;
  Object.assign(node.style, styles || {});
  if (text !== undefined) node.textContent = text;
  return node;
}

function dockIconSvg(tab, color) {
  const stroke = `fill="none" stroke="${color}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"`;
  if (tab === 0) {
    return `<svg width="22" height="24" viewBox="-1 -1 22 24"><polyline points="1,9 10,1 19,9 17,8 17,18 12,18 12,12 8,12 8,18 3,18 3,8" ${stroke}/></svg>`;
  }
  if (tab === 1) {
    let rects = '';
    for (const row of [3, 9, 15]) {
      rects += `<rect x="0" y="${row}" width="3" height="3" rx="1" fill="${color}"/>`
        + `<rect x="6" y="${row}" width="13" height="2" rx="1" fill="${color}"/>`;
    }
    return `<svg width="22" height="24" viewBox="-1 -1 22 24">${rects}</svg>`;
  }
  if (tab === 2) {
    return `<svg width="22" height="24" viewBox="-1 -1 22 24"><rect x="0" y="2" width="20" height="14" rx="3" ${stroke}/><rect x="9" y="15" width="2" height="4" fill="${color}"/><rect x="5" y="19" width="10" height="2" rx="1" fill="${color}"/></svg>`;
  }
  return `<svg width="22" height="24" viewBox="-1 -1 22 24"><rect x="6" y="0" width="8" height="13" rx="4" ${stroke}/><polyline points="4,9 4,11 6,14 9,15 11,15 14,14 16,11 16,9" ${stroke}/><rect x="9" y="15" width="2" height="4" fill="${color}"/><rect x="5" y="19" width="10" height="2" rx="1" fill="${color}"/></svg>`;
}

function renderHome() {
  const L = state.layout;
  const P = previewMode === 'css' ? localPalette(state.theme) : state.palette;
  const T = L.placeholder;
  const stage = $('homeStage');
  stage.innerHTML = '';
  stage.style.background = P.background;
  const add = (node) => { stage.appendChild(node); return node; };
  const ghost = (rect, label, color, size, align) => {
    if (!label) return;
    const node = el('ghost-text', { color, fontSize: `${size}px` }, label);
    box(node.style, rect);
    if (align === 'right') node.style.justifyContent = 'flex-end';
    add(node);
  };

  /* 顶栏：橙色竖条 + QIYE + 工具箱 / 电脑状态 / 日期 */
  const bar = el('brand-bar', { background: P.industrial, borderRadius: `${L.brandBar[4]}px` });
  box(bar.style, L.brandBar);
  add(bar);
  add(el('brand', {
    left: `${L.brandPos[0]}px`, top: `${L.brandPos[1]}px`, width: `${L.brandPos[2]}px`,
    color: P.ink, fontSize: `${L.labelFontSize}px`, fontWeight: '700', whiteSpace: 'nowrap',
  }, T.brand));
  ghost(L.toolboxButton, T.toolbox, P.signal, L.cnFontSize);
  ghost(L.pcButton, T.pc, P.signal, L.cnFontSize);
  ghost(L.dateButton, T.date, P.muted, L.cnFontSize, 'right');

  /* 时钟卡：封面居中铺满裁切 + 橙色冒号 + 角色待机首帧 */
  const [cx, cy, cw, ch, radius] = L.clockCard;
  const clock = el('card-box clock', { background: P.hero, borderRadius: `${radius}px` });
  box(clock.style, L.clockCard);
  const wallpaper = state.images.find((item) => item.id === state.wallpaper);
  if (wallpaper) {
    const scale = Math.max(L.coverScale, cw / 480, ch / 320);
    const img = document.createElement('img');
    img.className = 'abs cover-image';
    img.src = bust(wallpaper.imageUrl);
    img.alt = '封面';
    img.style.width = `${Math.round(480 * scale)}px`;
    img.style.height = `${Math.round(320 * scale)}px`;
    img.style.opacity = L.coverOpacity;
    clock.appendChild(img);
  } else {
    for (const [rx, ry, size] of [[79, -43, 165], [97, -25, 129]]) {
      clock.appendChild(el('ring', {
        left: `${rx}px`, top: `${ry}px`, width: `${size}px`, height: `${size}px`, borderColor: P.ring,
      }));
    }
  }
  clock.appendChild(el('caption', {
    left: `${L.captionOffset[0]}px`, top: `${L.captionOffset[1]}px`, color: P.heroMuted,
    fontSize: `${L.cnFontSize}px`, lineHeight: `${L.cnFontSize + 4}px`,
  }, T.caption));
  const clockTime = el('time', {
    left: `${L.timeOffset[0]}px`, top: `${L.timeOffset[1]}px`, width: '177px', height: `${L.timeLineHeight}px`,
    color: P.heroInk, fontSize: `${L.timeFontSize}px`, lineHeight: `${L.timeLineHeight}px`, fontWeight: '700',
  });
  const timeValue = T.time || '--:--';
  if (/^\d\d:\d\d$/.test(timeValue)) {
    [...timeValue].forEach((char, index) => {
      if (char === ':') return;
      clockTime.appendChild(el('digit', {
        left: `${index * (L.timeDigitAdvance + L.timeLetterSpace)}px`, top: '0px',
        fontSize: `${L.timeFontSize}px`, lineHeight: `${L.timeLineHeight}px`, color: P.heroInk, fontWeight: '700',
      }, char));
    });
    clockTime.appendChild(el('digit colon', {
      left: `${L.timeColonX - L.timeOffset[0]}px`, top: '0px',
      fontSize: `${L.timeFontSize}px`, lineHeight: `${L.timeLineHeight}px`, color: P.colon, fontWeight: '700',
    }, ':'));
  } else {
    clockTime.textContent = timeValue;
  }
  clock.appendChild(clockTime);
  const pw = Math.round(L.petFrame[0] * L.petScale), ph = Math.round(L.petFrame[1] * L.petScale);
  if (state.pet) {
    const petImg = document.createElement('img');
    petImg.className = 'abs pet-image';
    petImg.alt = '奶蛙';
    petImg.src = bust(`${state.pet.frameUrl}/idle/0`);
    Object.assign(petImg.style, {
      left: `${L.petOffset[0]}px`, top: `${L.petOffset[1]}px`, width: `${pw}px`, height: `${ph}px`,
    });
    clock.appendChild(petImg);
  } else {
    clock.appendChild(el('pet', {
      left: `${L.petOffset[0]}px`, top: `${L.petOffset[1]}px`, width: `${pw}px`, height: `${ph}px`,
      borderColor: P.heroMuted,
    }));
  }
  add(clock);

  ghost(L.todoButton, T.todo, P.heroInk, L.cnFontSize);

  /* 提醒卡：有提醒 / 暂无提醒两种文案 */
  const [rx, ry, rw, rh, rr] = L.reminderCard;
  const reminder = el('card-box', {
    background: P.paper, borderRadius: `${rr}px`, border: `${L.cardBorder}px solid ${P.line}`,
  });
  box(reminder.style, L.reminderCard);
  const bell = el('bell', { left: `${L.bellOffset[0]}px`, top: `${L.bellOffset[1]}px` });
  bell.innerHTML = `<svg width="16" height="18" viewBox="0 0 16 18"><path d="M8 1a5 5 0 0 0-5 5v4l-2 3h14l-2-3V6a5 5 0 0 0-5-5z" fill="${P.signal}"/><circle cx="8" cy="16" r="2" fill="${P.signal}"/></svg>`;
  reminder.appendChild(bell);
  reminder.appendChild(el('', {
    left: `${L.scheduleOffset[0]}px`, top: `${L.scheduleOffset[1]}px`, color: P.signal,
    fontSize: `${L.cnFontSize}px`, whiteSpace: 'nowrap',
  }, previewReminder ? T.schedule : T.emptySchedule));
  reminder.appendChild(el('', {
    left: `${L.reminderTitleOffset[0]}px`, top: `${L.reminderTitleOffset[1]}px`, color: P.ink,
    fontSize: `${L.labelFontSize}px`, fontWeight: '700', whiteSpace: 'nowrap',
  }, previewReminder ? T.reminder : T.emptyReminder));
  const arrow = el('arrow', { left: `${L.arrowOffset[0]}px`, top: `${L.arrowOffset[1]}px` });
  arrow.innerHTML = `<svg width="10" height="16" viewBox="0 0 10 16"><path d="M1 1 L8 8 L1 15" fill="none" stroke="${P.muted}" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/></svg>`;
  reminder.appendChild(arrow);
  add(reminder);

  /* 专注卡：未开始专注的默认状态 */
  const [fx, fy, fw, fh, fr] = L.focusCard;
  const focus = el('card-box', {
    background: P.paper, borderRadius: `${fr}px`, border: `${L.cardBorder}px solid ${P.line}`,
  });
  box(focus.style, L.focusCard);
  focus.appendChild(el('focus-ring', {
    left: `${L.focusIcon[0]}px`, top: `${L.focusIcon[1]}px`,
    width: `${L.focusIcon[2]}px`, height: `${L.focusIcon[2]}px`, borderColor: P.signal,
  }));
  focus.appendChild(el('focus-hand', {
    left: `${L.focusIcon[0] + 8}px`, top: `${L.focusIcon[1] + 3}px`,
    width: '2px', height: '6px', background: P.signal,
  }));
  focus.appendChild(el('focus-hand', {
    left: `${L.focusIcon[0] + 8}px`, top: `${L.focusIcon[1] + 8}px`,
    width: '5px', height: '2px', background: P.signal,
  }));
  focus.appendChild(el('', {
    left: `${L.durationOffset[0]}px`, top: `${L.durationOffset[1]}px`, color: P.muted,
    fontSize: `${L.cnFontSize}px`, whiteSpace: 'nowrap',
  }, T.duration));
  focus.appendChild(el('', {
    left: `${L.focusTitleOffset[0]}px`, top: `${L.focusTitleOffset[1]}px`, color: P.ink,
    fontSize: `${L.labelFontSize}px`, fontWeight: '700', whiteSpace: 'nowrap',
  }, T.focus));
  add(focus);
  const start = el('btn', {
    background: P.accent, color: P.onAccent, borderRadius: `${L.buttonRadius}px`, fontSize: `${L.cnFontSize}px`,
  }, T.start);
  box(start.style, L.startButton);
  add(start);

  /* 底栏：桌面 / 任务 / 工作台 / 助手（助手为深色主按钮） */
  const dock = el('dock', {
    left: '0px', top: `${L.dockTop}px`, width: `${L.canvas[0]}px`, height: `${L.dockHeight}px`, background: P.paper,
  });
  add(dock);
  L.dockButtons.forEach((rect, index) => {
    const selected = index === L.dockSelected;
    const assistant = index === L.dockAssistant;
    const item = el('dock-item', {
      background: selected ? P.surface : assistant ? P.accent : 'transparent',
      borderRadius: selected || assistant ? `${L.buttonRadius}px` : '0px',
    });
    box(item.style, rect);
    const icon = el('dock-icon', {
      left: `${L.dockIconX[index] - 1}px`, top: `${L.dockIconY - 1}px`, width: '22px', height: '24px',
    });
    icon.innerHTML = dockIconSvg(index, selected || assistant ? P.industrial : P.muted);
    item.appendChild(icon);
    const labelLeft = rect[2] / 2 + L.dockLabelOffset - L.dockLabelWidth / 2;
    item.appendChild(el('dock-label', {
      left: `${labelLeft}px`, top: '0px', width: `${L.dockLabelWidth}px`, height: `${L.dockButtonHeight}px`,
      lineHeight: `${L.dockButtonHeight}px`, textAlign: 'center',
      fontSize: `${selected || assistant ? L.labelFontSize : L.cnFontSize}px`,
      fontWeight: selected || assistant ? '700' : '400',
      color: selected ? P.ink : assistant ? P.onAccent : P.muted,
    }, T.dock[index]));
    add(item);
  });
}

/* ---------- 相册轮播 ---------- */
function renderAlbum() {
  const total = state.images.length;
  const image = $('albumImage');
  if (!total) { image.removeAttribute('src'); $('albumIndex').textContent = '还没有图片'; }
  else {
    albumIndex = Math.min(albumIndex, total - 1);
    image.src = bust(state.images[albumIndex].imageUrl);
    $('albumIndex').textContent = `${albumIndex + 1} / ${total}`;
  }
  $('albumPrev').disabled = total < 2;
  $('albumNext').disabled = total < 2;
  $('albumPlay').disabled = total < 2;
  $('albumPlay').textContent = playing ? '暂停' : '播放';
}
function albumStep(direction) {
  if (state.images.length < 2) return;
  albumIndex = (albumIndex + state.images.length + direction) % state.images.length;
  renderAlbum();
}
function togglePlay() {
  playing = !playing;
  clearInterval(playTimer);
  if (playing) playTimer = setInterval(() => albumStep(1), 10000);
  renderAlbum();
}

/* ---------- 裁剪 ---------- */
function currentItem() { return state.images.find((item) => item.id === selectedId) || null; }
function renderCrop() {
  const item = currentItem();
  $('cropPanel').classList.toggle('hidden', !item);
  $('cropEmpty').classList.toggle('hidden', !!item);
  if (!item) return;
  const source = $('cropSource');
  const url = bust(item.sourceUrl);
  if (source.dataset.url !== url) { source.dataset.url = url; source.src = url; }
  source.onload = () => drawCropBox();
  if (source.complete) drawCropBox();
  $('cropInfo').textContent = `${item.name} · 原图 ${item.width} × ${item.height} · 裁剪框 ${item.crop.w} × ${item.crop.h} @ (${item.crop.x}, ${item.crop.y}) → 输出 480 × 320`;
}
function maxCropWidth(item) { return Math.min(item.width, Math.floor(item.height * 1.5)); }
function drawCropBox() {
  const item = currentItem();
  const source = $('cropSource');
  if (!item || !source.naturalWidth) return;
  const scale = source.clientWidth / source.naturalWidth;
  Object.assign($('cropBox').style, {
    left: `${item.crop.x * scale}px`, top: `${item.crop.y * scale}px`,
    width: `${item.crop.w * scale}px`, height: `${item.crop.h * scale}px`,
  });
  $('cropSize').value = Math.round((item.crop.w / maxCropWidth(item)) * 100);
}
async function commitCrop(crop) {
  const item = currentItem();
  if (!item) return;
  try {
    const data = await track(post(`/api/images/${item.id}/crop`, crop));
    state = data.state;
    version += 1;
    renderAll();                      // 含服务端预览，裁剪后立刻刷新，不留旧图
  } catch (e) { /* 已提示 */ }
}
function bindCrop() {
  const stage = $('cropStage');
  const boxNode = $('cropBox');
  boxNode.addEventListener('pointerdown', (event) => {
    const item = currentItem();
    if (!item) return;
    boxNode.setPointerCapture(event.pointerId);
    cropDrag = { startX: event.clientX, startY: event.clientY, crop: { ...item.crop } };
    event.preventDefault();
  });
  boxNode.addEventListener('pointermove', (event) => {
    if (!cropDrag) return;
    const item = currentItem();
    const source = $('cropSource');
    const scale = source.clientWidth / source.naturalWidth;
    const dx = (event.clientX - cropDrag.startX) / scale;
    const dy = (event.clientY - cropDrag.startY) / scale;
    const x = Math.max(0, Math.min(item.width - cropDrag.crop.w, cropDrag.crop.x + dx));
    const y = Math.max(0, Math.min(item.height - cropDrag.crop.h, cropDrag.crop.y + dy));
    Object.assign(boxNode.style, { left: `${x * scale}px`, top: `${y * scale}px` });
    cropDrag.pending = { x: Math.round(x), y: Math.round(y), w: cropDrag.crop.w };
  });
  const finish = () => { if (cropDrag && cropDrag.pending) commitCrop(cropDrag.pending); cropDrag = null; };
  boxNode.addEventListener('pointerup', finish);
  boxNode.addEventListener('pointercancel', () => { cropDrag = null; });
  $('cropSize').addEventListener('input', () => {
    const item = currentItem();
    if (!item) return;
    const w = Math.max(3, Math.round(maxCropWidth(item) * Number($('cropSize').value) / 100));
    const h = Math.round(w / 1.5);
    const centerX = item.crop.x + item.crop.w / 2, centerY = item.crop.y + item.crop.h / 2;
    const x = Math.max(0, Math.min(item.width - w, Math.round(centerX - w / 2)));
    const y = Math.max(0, Math.min(item.height - h, Math.round(centerY - h / 2)));
    const source = $('cropSource');
    const scale = source.clientWidth / source.naturalWidth;
    Object.assign($('cropBox').style, { left: `${x * scale}px`, top: `${y * scale}px`, width: `${w * scale}px`, height: `${h * scale}px` });
    cropDrag = { pending: { x, y, w } };
  });
  $('cropSize').addEventListener('change', finish);
  $('cropReset').addEventListener('click', async () => {
    const item = currentItem();
    if (!item) return;
    applyState((await track(post(`/api/images/${item.id}/crop/reset`))).state);
  });
  stage.tabIndex = 0;
  stage.addEventListener('keydown', (event) => {
    const item = currentItem();
    if (!item || !['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown'].includes(event.key)) return;
    const step = event.shiftKey ? 10 : 1;
    const crop = { ...item.crop };
    if (event.key === 'ArrowLeft') crop.x -= step;
    if (event.key === 'ArrowRight') crop.x += step;
    if (event.key === 'ArrowUp') crop.y -= step;
    if (event.key === 'ArrowDown') crop.y += step;
    event.preventDefault();
    commitCrop(crop);
  });
  window.addEventListener('resize', drawCropBox);
}

/* ---------- 主题 ---------- */
function renderTheme() {
  const map = { background: ['bgColor', 'bgHex'], foreground: ['fgColor', 'fgHex'], accent: ['acColor', 'acHex'] };
  Object.entries(map).forEach(([key, [colorId, hexId]]) => {
    $(colorId).value = state.theme[key];
    if (document.activeElement !== $(hexId)) $(hexId).value = state.theme[key];
  });
  if (document.activeElement !== $('packName')) $('packName').value = state.name;
}
function pushThemeSoon() {
  pendingTheme = { ...state.theme };
  clearTimeout(themeTimer);
  themeTimer = setTimeout(async () => {
    themeTimer = null;
    const payload = pendingTheme; pendingTheme = null;
    if (!payload) return;
    try { applyState((await post('/api/theme', payload)).state); } catch (e) { /* 已提示 */ }
  }, 220);
}
function bindTheme() {
  const map = { background: ['bgColor', 'bgHex'], foreground: ['fgColor', 'fgHex'], accent: ['acColor', 'acHex'] };
  Object.entries(map).forEach(([key, [colorId, hexId]]) => {
    $(colorId).addEventListener('input', () => {
      state.theme[key] = $(colorId).value.toUpperCase();
      $(hexId).value = state.theme[key];
      renderHome();
      pushThemeSoon();
    });
    $(hexId).addEventListener('input', () => {
      const value = $(hexId).value.trim();
      if (!/^#[0-9a-fA-F]{6}$/.test(value)) return;
      state.theme[key] = value.toUpperCase();
      $(colorId).value = state.theme[key];
      renderHome();
      pushThemeSoon();
    });
  });
  $('packName').addEventListener('change', async () => {
    try { applyState((await track(post('/api/name', { name: $('packName').value }))).state); } catch (e) { renderTheme(); }
  });
}

/* ---------- 上传 ---------- */
async function upload(files) {
  if (!files || !files.length) return;
  const form = new FormData();
  Array.from(files).forEach((file) => form.append('files', file));
  say('正在导入图片…');
  try {
    const data = await track(api('/api/images', { method: 'POST', body: form }));
    selectedId = data.added.length ? data.added[data.added.length - 1].id : selectedId;
    applyState(data.state);
    if (data.errors && data.errors.length) {
      say(`导入 ${data.added.length} 张，${data.errors.length} 张失败：` + data.errors.map((e) => `${e.name}（${e.error}）`).join('；'), 'error');
    } else say(`已导入 ${data.added.length} 张图片`, 'ok');
  } catch (e) { /* 已提示 */ }
}
function bindUpload() {
  const zone = $('dropzone'), input = $('fileInput');
  zone.addEventListener('click', () => input.click());
  zone.addEventListener('keydown', (event) => { if (event.key === 'Enter' || event.key === ' ') input.click(); });
  input.addEventListener('change', () => { upload(input.files); input.value = ''; });
  ['dragenter', 'dragover'].forEach((n) => zone.addEventListener(n, (e) => { e.preventDefault(); zone.classList.add('over'); }));
  ['dragleave', 'drop'].forEach((n) => zone.addEventListener(n, (e) => { e.preventDefault(); zone.classList.remove('over'); }));
  zone.addEventListener('drop', (e) => upload(e.dataTransfer.files));
}

/* ---------- A08 导入资源包 ---------- */
function bindImport() {
  $('importBtn').addEventListener('click', () => $('importInput').click());
  $('importInput').addEventListener('change', async () => {
    const file = $('importInput').files[0];
    $('importInput').value = '';
    if (!file) return;
    const form = new FormData();
    form.append('file', file);
    say('正在导入资源包…');
    try {
      const data = await track(api('/api/import', { method: 'POST', body: form }));
      applyState(data.state);
      say('资源包已导入，相册顺序、壁纸、主题与可选内容均已恢复', 'ok');
    } catch (e) { /* 失败保留旧内容，已提示 */ }
  });
}

/* ---------- A06 角色 ---------- */
function renderPet() {
  const pet = state.pet;
  $('petStatus').textContent = pet ? `已添加（${pet.origin === 'builtin' ? '内置奶蛙' : pet.origin === 'import' ? '来自导入' : '自定义目录'}）` : '未添加角色';
  $('petRemove').classList.toggle('hidden', !pet);
  $('petPanel').classList.toggle('hidden', !pet);
  clearInterval(petTimer); petTimer = null;
  if (!pet) return;
  const tabs = $('petTabs');
  tabs.innerHTML = '';
  const labels = { idle: '待机', task: '任务', focus: '专注', listening: '聆听', thinking: '思考', speaking: '说话' };
  pet.states.forEach((s) => {
    const b = document.createElement('button');
    b.className = 'chip' + (s === petState ? ' active' : '');
    b.textContent = `${labels[s] || s} (${pet.counts[s]})`;
    b.addEventListener('click', () => { petState = s; petIndex = 0; renderPet(); });
    tabs.appendChild(b);
  });
  if (!pet.states.includes(petState)) petState = pet.states[0];
  $('petInfo').textContent = `${pet.width} × ${pet.height} · BGRA8888 · 每帧 ${pet.frameMilliseconds}ms · 当前 ${pet.counts[petState]} 帧`;
  $('petLicense').textContent = `许可：${pet.license || '见 LICENSE.txt'} ｜ 来源：${pet.source || '见 SOURCE.txt'}`;
  $('petPlay').textContent = petPlaying ? '暂停' : '播放';
  showPetFrame();
  if (petPlaying) petTimer = setInterval(() => { petIndex = (petIndex + 1) % pet.counts[petState]; showPetFrame(); }, pet.frameMilliseconds);
}
function showPetFrame() {
  if (!state.pet) return;
  $('petFrame').src = `${state.pet.frameUrl}/${petState}/${petIndex}?v=${version}`;
}
function bindPet() {
  $('petBuiltin').addEventListener('click', async () => {
    try { applyState((await track(post('/api/pet/builtin'))).state); say('已加载内置奶蛙', 'ok'); } catch (e) {}
  });
  $('petUpload').addEventListener('click', () => $('petDirInput').click());
  $('petDirInput').addEventListener('change', async () => {
    const files = Array.from($('petDirInput').files);
    $('petDirInput').value = '';
    if (!files.length) return;
    const form = new FormData();
    const paths = [];
    files.forEach((f) => { form.append('files', f); paths.push(f.webkitRelativePath || f.name); });
    form.append('paths', JSON.stringify(paths));
    say('正在校验角色目录…');
    try { applyState((await track(api('/api/pet', { method: 'POST', body: form }))).state); say('角色已添加', 'ok'); } catch (e) {}
  });
  $('petRemove').addEventListener('click', async () => {
    try { applyState((await track(api('/api/pet', { method: 'DELETE' }))).state); say('已移除角色', 'ok'); } catch (e) {}
  });
  $('petPlay').addEventListener('click', () => { petPlaying = !petPlaying; renderPet(); });
}

/* ---------- A07 工具箱 ---------- */
function renderToolbox() {
  [['meals', 'mealsList'], ['slips', 'slipsList']].forEach(([kind, listId]) => {
    const list = $(listId);
    list.innerHTML = '';
    const items = state.toolbox[kind] || [];
    if (!items.length) {
      const li = document.createElement('li');
      li.className = 'empty-note';
      li.textContent = '空（使用设备默认值）';
      list.appendChild(li);
    }
    items.forEach((text, index) => {
      const li = document.createElement('li');
      li.className = 'toolbox-item';
      li.innerHTML = `<span class="txt"></span>
        <button data-act="up" ${index === 0 ? 'disabled' : ''}>↑</button>
        <button data-act="down" ${index === items.length - 1 ? 'disabled' : ''}>↓</button>
        <button data-act="edit">编辑</button>
        <button data-act="del">删除</button>`;
      li.querySelector('.txt').textContent = text;
      li.addEventListener('click', (e) => {
        const act = e.target.dataset && e.target.dataset.act;
        if (!act) return;
        toolboxAction(kind, items, index, act, li);
      });
      list.appendChild(li);
    });
  });
}
async function sendToolbox(kind, items) {
  try { applyState((await track(post('/api/toolbox', { kind, items }))).state); } catch (e) { renderToolbox(); }
}
function toolboxAction(kind, items, index, act, li) {
  const next = [...items];
  if (act === 'del') { next.splice(index, 1); sendToolbox(kind, next); }
  else if (act === 'up') { [next[index - 1], next[index]] = [next[index], next[index - 1]]; sendToolbox(kind, next); }
  else if (act === 'down') { [next[index + 1], next[index]] = [next[index], next[index + 1]]; sendToolbox(kind, next); }
  else if (act === 'edit') {
    const span = li.querySelector('.txt');
    const input = document.createElement('input');
    input.type = 'text'; input.maxLength = 32; input.value = items[index];
    span.replaceWith(input);
    input.focus(); input.select();
    const commit = () => {
      const value = input.value.trim();
      const updated = [...items];
      if (value) updated[index] = value; else updated.splice(index, 1);
      sendToolbox(kind, updated);
    };
    input.addEventListener('blur', commit);
    input.addEventListener('keydown', (e) => { if (e.key === 'Enter') input.blur(); if (e.key === 'Escape') renderToolbox(); });
  }
}
function bindToolbox() {
  document.querySelectorAll('.add-btn').forEach((btn) => {
    btn.addEventListener('click', () => {
      const kind = btn.dataset.kind;
      const input = $(kind + 'Input');
      const value = input.value.trim();
      if (!value) return;
      input.value = '';
      sendToolbox(kind, [...(state.toolbox[kind] || []), value]);
    });
  });
  ['mealsInput', 'slipsInput'].forEach((id) => {
    $(id).addEventListener('keydown', (e) => { if (e.key === 'Enter') document.querySelector(`.add-btn[data-kind=${id.replace('Input', '')}]`).click(); });
  });
}

/* ---------- 导出与预览切换 ---------- */
function bindExport() {
  $('exportBtn').addEventListener('click', async () => {
    $('exportBtn').disabled = true;
    try {
      await flushPending();           // 先确保主题等编辑已落库，再导出
      const data = await post('/api/export');
      $('exportInfo').textContent = `已导出 ${data.file}（${data.files} 个文件，${data.bytes} 字节）。`;
      $('manifestView').textContent = JSON.stringify(data.manifest, null, 2);
      $('manifestView').classList.remove('hidden');
      $('checkCommand').textContent = data.checkCommand;
      $('checkCommand').classList.remove('hidden');
      $('downloadLink').classList.remove('hidden');
      say('导出完成，可在另一个终端运行自测命令', 'ok');
    } catch (e) {
      invalidateExport();             // 导出失败也清掉旧结果
    } finally {
      $('exportBtn').disabled = false;
    }
  });
}
function refreshServerPreview() {
  $('serverPreview').src = bust(`/api/preview.png?reminder=${previewReminder ? 1 : 0}`);
}
function bindPreviewMode() {
  const setMode = (mode) => {
    previewMode = mode;
    $('modeCss').classList.toggle('active', mode === 'css');
    $('modeServer').classList.toggle('active', mode === 'server');
    $('homeStage').classList.toggle('hidden', mode !== 'css');
    $('serverPreview').classList.toggle('hidden', mode !== 'server');
    if (mode === 'server') refreshServerPreview(); else renderHome();
  };
  $('modeCss').addEventListener('click', () => setMode('css'));
  $('modeServer').addEventListener('click', () => setMode('server'));
}
function bindReminderToggle() {
  const setReminder = (value) => {
    previewReminder = value;
    $('reminderOn').classList.toggle('active', value);
    $('reminderOff').classList.toggle('active', !value);
    if (previewMode === 'server') refreshServerPreview(); else renderHome();
  };
  $('reminderOn').addEventListener('click', () => setReminder(true));
  $('reminderOff').addEventListener('click', () => setReminder(false));
}

function renderAll() {
  renderList();
  renderTheme();
  renderHome();
  renderAlbum();
  renderCrop();
  renderPet();
  renderToolbox();
  if (previewMode === 'server') refreshServerPreview();
}

bindUpload();
bindCrop();
bindTheme();
bindImport();
bindPet();
bindToolbox();
bindExport();
bindPreviewMode();
bindReminderToggle();
$('albumPrev').addEventListener('click', () => albumStep(-1));
$('albumNext').addEventListener('click', () => albumStep(1));
$('albumPlay').addEventListener('click', togglePlay);
renderAll();
