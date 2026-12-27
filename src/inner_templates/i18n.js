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

    // What a screen reader hears of an element: the spoken form of qzSetSpokenText, else its text
    function spokenOf(el) {
        const first = el.firstElementChild;
        if (first && first.getAttribute('aria-hidden') === 'true' && first.nextElementSibling) {
            return first.nextElementSibling.textContent;
        }
        return el.textContent;
    }

    // The "-" and "+" buttons of the floating window, all alike to a screen reader: each gets a name with the
    // title of its metric, "Decrease SPEED". The title is the cell of its row in the table, or the name over
    // the value in the bar of hfloating.htm. Run again after the titles change (translations, below) and
    // after the page builds the bar again
    window.qzNameStepButtons = function (container) {
        container.querySelectorAll('button[onclick$="Minus()"], button[onclick$="Plus()"]').forEach((button) => {
            const down = button.getAttribute('onclick').endsWith('Minus()');
            const metric = button.closest('tr, .metric');
            const title = metric && metric.querySelector('td[data-i18n], .metric-name');
            const verb = down ? window.qzTranslate('common.decrease', 'Decrease')
                : window.qzTranslate('common.increase', 'Increase');
            button.setAttribute('aria-label', title ? verb + ' ' + title.textContent.trim() : verb);
        });
    };

    // A table of a row of labels over a row of values (the summary of a workout on the chart pages):
    // a screen reader read the three labels of a row and then the three values. A table marked
    // data-qz-reader-pairs reads each value with its label, "Калорії: 341 ккал": the label cells are
    // hidden from the reader and each value cell starts with its label in a span the screen does not
    // show. A label row: some cells with data-i18n (on the cell or a child), the others empty (a gap
    // in the grid). Run again after the labels change (translations, below) and after the page
    // writes the values (they replace the span)
    function isLabelCell(cell) {
        return cell.hasAttribute('data-i18n') || cell.querySelector('[data-i18n]') !== null;
    }

    // Whether the page hides this label itself: the pages hide a label with its own style (the
    // resistance label with visibility, the elevation gain label with display). Not the computed style:
    // while the workout loads the history page hides the whole summary (html.qz-loading), and visibility
    // is inherited, so every label would count as hidden and get no prefix
    function shown(el) {
        return el.style.display !== 'none' && el.style.visibility !== 'hidden';
    }

    // The label a reader hears for a cell: the cell itself, or its shown labelled child (the
    // resistance and the elevation gain labels share a cell and one of them is hidden); empty when
    // the label is hidden, as when there were no resistance values
    function labelOf(cell) {
        if (cell.hasAttribute('data-i18n')) {
            return shown(cell) ? spokenOf(cell) : '';
        }
        const labels = Array.prototype.filter.call(cell.querySelectorAll('[data-i18n]'), shown);
        return labels.length ? spokenOf(labels[0]) : '';
    }
    window.qzPairReaderLabels = function (table) {
        if (!table || !table.rows) {
            return;
        }
        const rows = table.rows;
        for (let r = 0; r + 1 < rows.length; r++) {
            const labels = rows[r].cells;
            const values = rows[r + 1].cells;
            if (!Array.prototype.some.call(labels, isLabelCell)
                || !Array.prototype.every.call(labels, (c) => isLabelCell(c) || c.textContent.trim() === '')) {
                continue;
            }
            for (let i = 0; i < labels.length && i < values.length; i++) {
                const value = values[i];
                Array.prototype.slice.call(value.children).forEach((child) => {
                    if (child.hasAttribute('data-qz-reader-label')) {
                        value.removeChild(child);
                    }
                });
                labels[i].setAttribute('aria-hidden', 'true');
                const label = labelOf(labels[i]).trim();
                if (!label) {
                    continue;
                }
                const prefix = document.createElement('span');
                prefix.setAttribute('style', SPOKEN_STYLE);
                prefix.setAttribute('data-html2canvas-ignore', 'true');
                prefix.setAttribute('data-qz-reader-label', '');
                prefix.textContent = label + ': ';
                value.insertBefore(prefix, value.firstChild);
            }
            r++;
        }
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
        container.querySelectorAll('table[data-qz-reader-pairs]').forEach((table) => window.qzPairReaderLabels(table));
        container.querySelectorAll('table[data-qz-step-names]').forEach((table) => window.qzNameStepButtons(table));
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
