/*
    This file is part of GTgram.

    GTgram is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    GTgram is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with GTgram. If not, see <http://www.gnu.org/licenses/>.
*/

// Display-only removal of advertising footers from channel posts, e.g.
//
//   Shared by Derek
//   via @MemeFarm_bot • @Memee
//
//   Rainbet.com the #1 Non-KYC Crypto Casino & Sportsbook @rainbetcom
//
// Only a block of lines at the END of the text is ever removed, and only
// while every line in it looks like an ad, an attribution or a bare list of
// @handles/links. The first line that looks like real content stops it, so
// ad words in the body of a post are never touched. Nothing sent to or kept
// by TDLib changes; this only rewrites the formattedText used for display.

.pragma library

// Words that, together with a link or @handle on the same line, mark a promo.
// Kept to words that are almost never the point of a post's last line.
var promoRegExp = new RegExp("(casino|sportsbook|betting|\\bbets?\\b|bookmaker|free ?spins|jackpot|roulette|"
    + "non[- ]?kyc|no[- ]?kyc|promo ?code|bonus|cashback|giveaway|referral|"
    + "sponsored|advertis|#ad\\b|#promo\\b|"
    + "subscribe|join (us|now|our|the)|sign ?up|register now|"
    + "earn \\$|make money|trading signals?)", "i");

// "Shared by Derek", "Posted by @x", "Submitted by ..." (short lines only).
var attributionRegExp = /^\s*(shared|posted|sent|submitted|uploaded)\s+by\s+\S/i;
// "via @SomethingBot" anywhere in the line.
var viaBotRegExp = /\bvia\s+@\w*bot\b/i;

var mentionRegExp = /@[A-Za-z0-9_]{3,}/g;
var telegramLinkRegExp = /(https?:\/\/)?(t\.me|telegram\.me)\/\S+/gi;
var urlRegExp = /(https?:\/\/\S+|\b[A-Za-z0-9-]+\.(com|net|org|io|me|gg|bet|casino|xyz|app|co|cc|vip|top|club|win|pro|tv|link|site|online|fun)\b(\/\S*)?)/i;
// What may remain on a "bare footer" line once @handles and t.me links are gone.
var footerLeftoverRegExp = /^[\s•·|\/\\\-–—_:;,.!>»«<*+~=#()\[\]\u2190-\u21FF\u2600-\u27BF\uD83C-\uDBFF\uDC00-\uDFFF\uFE0F\u200D]*$/;

var MAX_ATTRIBUTION_LENGTH = 60;
var MAX_PROMO_LENGTH = 250;

function parseKeywords(keywordString) {
    var result = [];
    if (!keywordString) {
        return result;
    }
    var parts = keywordString.split(/[,\n]/);
    for (var i = 0; i < parts.length; i++) {
        var keyword = parts[i].trim().toLowerCase();
        if (keyword.length > 0) {
            result.push(keyword);
        }
    }
    return result;
}

function lineHasLinkEntity(entities, start, end) {
    if (!entities) {
        return false;
    }
    for (var i = 0; i < entities.length; i++) {
        var entity = entities[i];
        if (!entity || !entity.type) {
            continue;
        }
        var type = entity.type["@type"];
        if (type !== "textEntityTypeUrl" && type !== "textEntityTypeTextUrl"
                && type !== "textEntityTypeMention" && type !== "textEntityTypeMentionName") {
            continue;
        }
        if (entity.offset < end && (entity.offset + entity.length) > start) {
            return true;
        }
    }
    return false;
}

// What a line looks like: not an ad, a "weak" footer line (a credit or a bare
// list of @handles, harmless on its own) or a "strong" one (a promo, or one of
// the user's own keywords).
var AD_NONE = 0;
var AD_WEAK = 1;
var AD_STRONG = 2;

function classifyLine(line, hasLinkEntity, keywords) {
    var lower = line.toLowerCase();
    for (var i = 0; i < keywords.length; i++) {
        if (lower.indexOf(keywords[i]) !== -1) {
            return AD_STRONG;
        }
    }

    if (viaBotRegExp.test(line)) {
        return AD_WEAK;
    }
    if (line.length <= MAX_ATTRIBUTION_LENGTH && attributionRegExp.test(line)) {
        return AD_WEAK;
    }

    // A line that is nothing but @handles / t.me links / separators, like
    // "@Memee" or "via @x • @y". Plain web links are left alone: a lone
    // link at the end of a post is usually the content itself.
    var withoutHandles = line.replace(telegramLinkRegExp, "").replace(mentionRegExp, "");
    if (withoutHandles.length !== line.length && footerLeftoverRegExp.test(withoutHandles)) {
        return AD_WEAK;
    }
    // A short promo line that points somewhere.
    var pointsSomewhere = hasLinkEntity || withoutHandles.length !== line.length || urlRegExp.test(line);
    if (pointsSomewhere && line.length <= MAX_PROMO_LENGTH && promoRegExp.test(line)) {
        return AD_STRONG;
    }
    return AD_NONE;
}

// Returns { cut, strong }: the length the text should be cut to (text.length
// if nothing goes), and whether a strong ad line was among the removed ones.
function findAdCut(text, entities, keywords) {
    var cut = text.length;
    var end = text.length;
    var removedSomething = false;
    var strong = false;
    while (end > 0) {
        var start = text.lastIndexOf("\n", end - 1) + 1;
        var line = text.substring(start, end);
        if (line.trim().length > 0) {
            var kind = classifyLine(line, lineHasLinkEntity(entities, start, end), keywords);
            if (kind === AD_NONE) {
                break;
            }
            if (kind === AD_STRONG) {
                strong = true;
            }
            removedSomething = true;
            cut = start;
        }
        end = start > 0 ? start - 1 : 0;
    }
    if (!removedSomething) {
        return { cut: text.length, strong: false };
    }
    // Drop the whitespace left in front of the footer as well.
    while (cut > 0 && /\s/.test(text.charAt(cut - 1))) {
        cut--;
    }
    return { cut: cut, strong: strong };
}

// formattedText: TDLib formattedText ({text, entities}).
// allowEmpty: whether the whole text may disappear (fine for media captions,
// not for plain text messages).
// Returns a new formattedText, or the original object if nothing was removed.
// A text message that is nothing but an ad (at least one promo/keyword line,
// not just a credit or an @handle) comes back empty with adOnly set, so the
// caller can show a short "Ad hidden" note instead.
function stripAdFooter(formattedText, keywordString, allowEmpty) {
    if (!formattedText || !formattedText.text) {
        return formattedText;
    }
    var text = formattedText.text;
    var entities = formattedText.entities || [];
    var result = findAdCut(text, entities, parseKeywords(keywordString));
    var cut = result.cut;
    if (cut >= text.length) {
        return formattedText;
    }
    if (cut === 0 && !allowEmpty) {
        if (result.strong) {
            return { "@type": formattedText["@type"], text: "", entities: [], adOnly: true };
        }
        return formattedText;
    }
    var newEntities = [];
    for (var i = 0; i < entities.length; i++) {
        var entity = entities[i];
        if (entity.offset >= cut) {
            continue;
        }
        if (entity.offset + entity.length > cut) {
            newEntities.push({ "@type": entity["@type"], offset: entity.offset, length: cut - entity.offset, type: entity.type });
        } else {
            newEntities.push(entity);
        }
    }
    return { "@type": formattedText["@type"], text: text.substring(0, cut), entities: newEntities };
}
