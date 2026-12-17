(function () {
    window.QZ_TRANSLATIONS = window.QZ_TRANSLATIONS || {};

    window.qzSetTranslations = function (translations) {
        window.QZ_TRANSLATIONS = translations || {};
        let event;
        if (typeof CustomEvent === 'function') {
            event = new CustomEvent('qz-translations-updated');
        } else {
            event = document.createEvent('Event');
            event.initEvent('qz-translations-updated', true, true);
        }
        document.dispatchEvent(event);
    };

    window.qzTranslate = function (key, fallback) {
        const translated = window.QZ_TRANSLATIONS && window.QZ_TRANSLATIONS[key];
        return translated || fallback || key;
    };

    // A text whose short form a screen reader reads as another word (TalkBack with Google TTS reads
    // the Ukrainian "Сер." of "average" as "серія", "series"): the screen keeps the short form, hidden
    // from VoiceOver and TalkBack, and they read the spoken form from a span the screen does not show.
    // No spoken form, or the same text: plain text, as before
    const SPOKEN_STYLE = 'position: absolute; width: 1px; height: 1px; margin: -1px; padding: 0; border: 0;'
        + ' overflow: hidden; clip: rect(0 0 0 0); white-space: nowrap;';

    window.qzSetSpokenText = function (el, text, spoken) {
        if (!el) {
            return;
        }
        if (!spoken || spoken === text) {
            el.textContent = text;
            return;
        }
        const shown = document.createElement('span');
        shown.setAttribute('aria-hidden', 'true');
        shown.textContent = text;
        const heard = document.createElement('span');
        heard.setAttribute('style', SPOKEN_STYLE);
        heard.setAttribute('data-html2canvas-ignore', 'true'); // not in the picture to share
        heard.textContent = spoken;
        el.textContent = '';
        el.appendChild(shown);
        el.appendChild(heard);
    };

    // The text on the screen of an element set by qzSetSpokenText, without its spoken form
    function shownText(el) {
        const first = el.firstElementChild;
        return first && first.getAttribute('aria-hidden') === 'true' ? first.textContent : el.textContent;
    }

    // The language of the translation (key qz.languageCode, "en" without one), as a BCP 47 tag
    function languageTag() {
        return window.qzTranslate('qz.languageCode', 'en').split('_').join('-');
    }

    // A number with its unit in words, for a screen reader: "158 ударів за хвилину" for "158 уд/хв". The
    // unit takes the plural form of the number in the language of the app: the keys <key>.one, .few,
    // .many and .other hold the forms of the CLDR categories Intl.PluralRules gives (a language without
    // a category translates its key as .other; a category with no key - zero, two - takes .other).
    // forms - the English texts, { one, other }, with {value}, for a page without translations
    window.qzSpokenValue = function (value, key, forms) {
        const number = Number(value);
        const digits = { maximumFractionDigits: 1 };
        let category = 'other';
        let written = String(value);
        try {
            category = new Intl.PluralRules(languageTag(), digits).select(number);
            written = new Intl.NumberFormat(languageTag(), digits).format(number);
        } catch (e) {
            // no Intl or an unknown tag: the "other" form and the number as it is
        }
        const translations = window.QZ_TRANSLATIONS || {};
        const form = translations[key + '.' + category] || translations[key + '.other']
            || (category === 'one' ? forms.one : forms.other);
        return form.split('{value}').join(written);
    };

    window.qzApplyTranslations = function (root) {
        const container = root || document;
        container.querySelectorAll('[data-i18n]').forEach((el) => {
            const text = window.qzTranslate(el.dataset.i18n, shownText(el));
            if (el.dataset.i18nSpoken) {
                // not qzTranslate: with no translations yet it gives the key itself
                window.qzSetSpokenText(el, text, window.QZ_TRANSLATIONS[el.dataset.i18nSpoken] || '');
            } else {
                el.textContent = text;
            }
        });
        container.querySelectorAll('[data-i18n-placeholder]').forEach((el) => {
            el.setAttribute('placeholder', window.qzTranslate(el.dataset.i18nPlaceholder, el.getAttribute('placeholder') || ''));
        });
        container.querySelectorAll('[data-i18n-title]').forEach((el) => {
            el.setAttribute('title', window.qzTranslate(el.dataset.i18nTitle, el.getAttribute('title') || ''));
        });
        // The name a screen reader reads, when it differs from the visible text
        container.querySelectorAll('[data-i18n-aria-label]').forEach((el) => {
            el.setAttribute('aria-label', window.qzTranslate(el.dataset.i18nAriaLabel, el.getAttribute('aria-label') || ''));
        });
    };

    window.qzRequestTranslations = function () {
        if (typeof MainWSQueueElement === 'undefined') {
            return Promise.resolve(null);
        }
        const request = new MainWSQueueElement({ msg: 'webtranslations', content: {} }, function (response) {
            if (response.msg === 'R_webtranslations') {
                return response.content;
            }
            return null;
        }, 15000, 3);
        return request.enqueue().then((translations) => {
            if (translations) {
                window.qzSetTranslations(translations);
            }
            return translations;
        });
    };

    function requestTranslationsWhenReady(attempts) {
        if (window.QZ_OFFLINE || attempts <= 0) {
            return;
        }
        if (typeof MainWSQueueElement !== 'undefined') {
            window.qzRequestTranslations().catch(() => {});
            return;
        }
        setTimeout(() => requestTranslationsWhenReady(attempts - 1), 250);
    }

    document.addEventListener('DOMContentLoaded', () => {
        window.qzApplyTranslations();
        requestTranslationsWhenReady(20);
    });
    document.addEventListener('qz-translations-updated', () => window.qzApplyTranslations());
}());
