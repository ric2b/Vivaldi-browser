// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved
// chrome://reader page logic.

import {sendWithPromise} from 'chrome://resources/js/cr.js';

const AVERAGE_READ_WORDS = 225;
const DEFAULT_CHAR_THRESHOLD = 300;  // Readability default is 500.
const CLASSES_TO_PRESERVE = [
  'caption',
  'emoji',
  'hidden',
  'invisible',
  'sr-only',
  'visually-hidden',
  'visuallyhidden',
  'wp-caption',
  'wp-caption-text',
  'wp-smiley',
];

function createHtmlPolicy() {
  try {
    return window.trustedTypes.createPolicy('reader-html-policy', {
      createHTML: html => html,
      createScript: () => '',
      createScriptURL: () => '',
    });
  } catch (e) {
    console.error('Could not create the reader Trusted Types policy', e);
    return null;
  }
}
const htmlPolicy = createHtmlPolicy();

// State ------------------------------------------------------------------
// Fills in any key the stored preference lacks.
const STYLE_DEFAULTS = {
  fontFamily: 'sans-serif',
  fontSize: 1.3,
  lineHeight: 1.5,
  width: 64,
  fullWidth: false,
  themeStyle: 'light',
  writingMode: 'unset',
};

let originalUrl = '';
let style = {...STYLE_DEFAULTS};

function applyStoredStyle(storedStyle) {
  style = {...STYLE_DEFAULTS, ...storedStyle};
  applyStyle();
}

window.vivaldiReaderApplyStyle = applyStoredStyle;

// C++ bridge -------------------------------------------------------------
function fetchPage(url) {
  return sendWithPromise('fetchPage', url);
}
function getReaderStyle() {
  return sendWithPromise('getReaderStyle');
}
function openLink(url) {
  sendWithPromise('openLink', url);
}
function reportTranslateDone(result) {
  sendWithPromise('translateDone', result);
}

// Translation ------------------------------------------------------------
// The chrome://reader page is a WebUI page, so it is excluded from Vivaldi's
// normal in-page translation pipeline (which is gated on translatable URLs and
// injects the translate script into the page's isolated world). Instead, the
// reader page translates its own rendered article directly against Vivaldi's
// translation server. The browser process triggers this via ExecuteJavaScript
// (see TabsPrivateTranslatePageFunction) and the page reports the result back
// through reportTranslateDone() (handled by ReaderHandler::HandleTranslateDone,
// which broadcasts the corresponding tabsPrivate events so the UI state stays
// in sync).
const kTranslateServerDefault = 'https://mimir2.vivaldi.com/api/translate';
const kTranslateMaxTextLength = 1500;
const kTranslateBannedTags = new Set([
  'SCRIPT', 'STYLE', 'NOSCRIPT', 'SVG', 'CODE', 'KBD', 'MATH', 'SAMP',
  'TEMPLATE', 'IFRAME', 'VIDEO', 'AUDIO', 'CANVAS',
]);
const translateState = {
  serverUrl: kTranslateServerDefault,
  originalUnits: [],  // Array of {node, text, isElement} captured before translate.
  isTranslated: false,
  originalLang: '',
  targetLang: '',
};

// Collects translatable text from `root`. Leaf elements (no element children)
// are treated as single units so their text is translated as a whole; for
// elements with mixed content, the direct text nodes are captured separately.
function collectTextUnits(root) {
  const units = [];
  const visit = node => {
    if (node.nodeType !== Node.ELEMENT_NODE) {
      return;
    }
    if (kTranslateBannedTags.has(node.tagName)) {
      return;
    }
    const childNodes = Array.from(node.childNodes);
    const hasElementChild =
        childNodes.some(child => child.nodeType === Node.ELEMENT_NODE);
    if (!hasElementChild) {
      const text = node.textContent;
      if (text && text.trim()) {
        units.push({node, text, isElement: true});
      }
      return;
    }
    for (const child of childNodes) {
      if (child.nodeType === Node.TEXT_NODE) {
        if (child.nodeValue && child.nodeValue.trim()) {
          units.push({node: child, text: child.nodeValue, isElement: false});
        }
      } else if (child.nodeType === Node.ELEMENT_NODE) {
        visit(child);
      }
    }
  };
  for (const child of root.children) {
    visit(child);
  }
  return units;
}

function setUnitText(unit, text) {
  if (unit.isElement) {
    unit.node.textContent = text;
  } else {
    unit.node.nodeValue = text;
  }
}

// Splits `text` into chunks of at most `max` characters, preferring to break on
// sentence, line, or space boundaries so translations stay coherent.
function splitIntoChunks(text, max) {
  const chunks = [];
  let remaining = text;
  while (remaining.length > max) {
    let cut = remaining.lastIndexOf('.', max);
    if (cut < max * 0.5) {
      cut = remaining.lastIndexOf('\n', max);
    }
    if (cut < max * 0.5) {
      cut = remaining.lastIndexOf(' ', max);
    }
    if (cut < max * 0.5) {
      cut = max;
    }
    chunks.push(remaining.slice(0, cut));
    remaining = remaining.slice(cut);
  }
  if (remaining) {
    chunks.push(remaining);
  }
  return chunks;
}

async function requestTranslation(texts, sourceLang, targetLang) {
  // The chrome://reader page cannot fetch cross-origin (WebUI pages are subject
  // to CORS and the chrome:// origin is not allowed by the translate server),
  // so the request is made in the browser process via ReaderHandler.
  const data = await sendWithPromise('translateText', {
    texts,
    from: sourceLang || '',
    to: targetLang || 'en',
    serverUrl: translateState.serverUrl,
  });
  if (!data || typeof data !== 'object' || !Array.isArray(data.translatedText)) {
    throw new Error('unexpected translate response');
  }
  return data;
}

// Restores the previously captured original text. Does not report to the
// browser; the caller decides whether to report.
function restoreOriginalUnits() {
  for (const unit of translateState.originalUnits) {
    setUnitText(unit, unit.text);
  }
  translateState.originalUnits = [];
  translateState.isTranslated = false;
}

// Translates the rendered article. `serverUrl` may be empty (falls back to the
// default). `sourceLang` may be empty to let the server auto-detect.
async function startTranslate(sourceLang, targetLang, serverUrl) {
  if (serverUrl) {
    translateState.serverUrl = serverUrl;
  }
  if (translateState.isTranslated) {
    restoreOriginalUnits();
  }
  const articleEl = document.getElementById('reader-article');
  if (!articleEl) {
    console.warn('Reader translate: no #reader-article element');
    return;
  }
  const units = collectTextUnits(articleEl);
  if (!units.length) {
    console.warn('Reader translate: no text units to translate');
    return;
  }
  // Split long units into chunks so every text sent to the server stays within
  // the per-text length limit.
  const items = [];  // Array of {unit, text}
  for (const unit of units) {
    if (unit.text.length <= kTranslateMaxTextLength) {
      items.push({unit, text: unit.text});
    } else {
      splitIntoChunks(unit.text, kTranslateMaxTextLength)
          .forEach(chunk => items.push({unit, text: chunk}));
    }
  }
  const texts = items.map(item => item.text);
  let data;
  try {
    data = await requestTranslation(texts, sourceLang, targetLang);
  } catch (e) {
    console.warn('Reader translate failed', e);
    reportTranslateDone({
      kind: 'translate',
      isTranslated: false,
      error: 'network',
      originalLang: sourceLang,
      translatedLang: targetLang,
    });
    return;
  }
  // Map the (possibly chunked) translations back onto their source units.
  const perUnit = new Map();
  items.forEach((item, i) => {
    const translated = data.translatedText[i] !== undefined ?
        data.translatedText[i] :
        item.text;
    perUnit.set(item.unit, (perUnit.get(item.unit) || '') + translated);
  });
  translateState.originalUnits = units;
  translateState.isTranslated = true;
  translateState.originalLang = sourceLang;
  translateState.targetLang = targetLang;
  for (const unit of units) {
    const translated = perUnit.get(unit);
    if (translated) {
      setUnitText(unit, translated);
    }
  }
  reportTranslateDone({
    kind: 'translate',
    isTranslated: true,
    error: 'no_error',
    originalLang: sourceLang,
    translatedLang: targetLang,
    detectedSourceLanguage: data.detectedSourceLanguage || '',
  });
}

function revertTranslate() {
  if (!translateState.isTranslated) {
    return;
  }
  const originalLang = translateState.originalLang;
  const targetLang = translateState.targetLang;
  restoreOriginalUnits();
  reportTranslateDone({
    kind: 'revert',
    isTranslated: false,
    error: 'no_error',
    originalLang,
    translatedLang: targetLang,
  });
}

window.__readerTranslate = {
  start: startTranslate,
  revert: revertTranslate,
};

// Rendering --------------------------------------------------------------
function buildArticle(article) {
  const words = article.textContent.split(' ').filter(
      elem => elem.length && !/\r?\n|\r/.test(elem),
  );
  const readingTime = Math.round(words.length / AVERAGE_READ_WORDS);
  const readText =
      readingTime === 1
          ? `Read time: ${readingTime} minute`
          : `Read time: ${readingTime} minutes`;

  const heading = document.createElement('h1');
  heading.textContent = article.title;

  const byline = document.createElement('p');
  byline.className = 'byline';
  byline.textContent =
      article.byline ? `${article.byline} — ${readText}` : readText;

  const content = document.createElement('article');
  content.className = 'entry-content';
  content.setAttribute('dir', article.dir || 'auto');
  content.innerHTML = htmlPolicy.createHTML(article.content);

  return [heading, byline, document.createElement('hr'), content];
}

function setCssVar(name, value) {
  if (typeof value === 'string' && value) {
    document.body.style.setProperty(name, value);
  } else {
    document.body.style.removeProperty(name);
  }
}

function applyStyle() {
  const vertical = style.writingMode === 'vertical-rl';
  const body = document.body;
  body.dataset.theme = style.themeStyle;
  setCssVar('--reader-bg', style['--colorBg']);
  setCssVar('--reader-fg', style['--colorFg']);
  setCssVar('--reader-link', style['--colorHighlightBg']);
  body.classList.toggle('vertical', vertical);
  body.style.fontFamily = style.fontFamily;
  body.style.fontSize = `${style.fontSize}em`;
  body.style.lineHeight = String(style.lineHeight);
  body.style.writingMode = vertical ? style.writingMode : 'unset';
  // Full width gives up on the column; vertical text measures its height.
  const measure = style.fullWidth === true ?
      (vertical ? '100%' : 'none') :
      `${style.width}ch`;
  body.style.setProperty('--reader-measure', measure);
}

function setStatus(message, isError) {
  const loading = document.getElementById('reader-loading');
  const error = document.getElementById('reader-error');
  if (loading) {
    loading.hidden = true;
  }
  if (error) {
    if (message) {
      error.textContent = message;
      error.hidden = false;
      error.style.color = isError ? 'var(--reader-fg)' : 'inherit';
    } else {
      error.hidden = true;
    }
  }
}

// Link handling ----------------------------------------------------------
function handleContentClick(event) {
  const clickedLink = event.target.closest?.('a');
  const href = clickedLink?.getAttribute('href');
  if (
      !clickedLink ||
      !href ||
      href.startsWith('#') ||
      event.altKey ||
      event.ctrlKey ||
      event.shiftKey ||
      event.button !== 0
  ) {
    return;
  }
  event.preventDefault();
  // Resolve the raw href against the original URL; the link's .href property
  // would be resolved against this chrome://reader document instead.
  let resolved;
  try {
    resolved = new URL(href, originalUrl).toString();
  } catch {
    return;
  }
  if (resolved.startsWith('http://') || resolved.startsWith('https://')) {
    openLink(resolved);
  }
}

// Init -------------------------------------------------------------------
async function init() {
  const params = new URLSearchParams(location.search);
  originalUrl = params.get('path') || '';

  const articleEl = document.getElementById('reader-article');
  articleEl.addEventListener('click', handleContentClick);

  try {
    applyStoredStyle(await getReaderStyle());
  } catch (e) {
    console.warn('Failed to load reader style', e);
    applyStoredStyle();
  }

  if (!originalUrl) {
    setStatus('No article URL provided.', true);
    return;
  }

  let html;
  try {
    html = await fetchPage(originalUrl);
  } catch (e) {
    console.warn('Failed to fetch page', e);
    html = null;
  }
  if (!html) {
    setStatus('Could not load this page in Reader Mode.', true);
    return;
  }

  if (!htmlPolicy) {
    setStatus('Reader Mode is unavailable.', true);
    return;
  }

  const doc = new DOMParser().parseFromString(
      htmlPolicy.createHTML(html), 'text/html');
  const baseTag = doc.createElement('base');
  baseTag.href = originalUrl;
  doc.head?.appendChild(baseTag);

  const readability = new Readability(doc, {
    classesToPreserve: CLASSES_TO_PRESERVE,
    charThreshold: DEFAULT_CHAR_THRESHOLD,
    htmlPolicy,
  });
  const parsed = readability.parse();
  if (!parsed) {
    setStatus('This page does not look like a readable article.', true);
    return;
  }

  setStatus('');
  articleEl.replaceChildren(...buildArticle(parsed));
  if (parsed.title) {
    document.title = parsed.title;
  }
}

document.addEventListener('DOMContentLoaded', init);
