/*
    Copyright (C) 2020 Sebastian J. Wolf and other contributors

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

.pragma library

// Languages offered in the settings, under their own names. TDLib knows more of
// them; the language of the phone is used even if it is not listed here.
var languages = [
    { code: "ar", name: "العربية" },
    { code: "be", name: "Беларуская" },
    { code: "bg", name: "Български" },
    { code: "bn", name: "বাংলা" },
    { code: "ca", name: "Català" },
    { code: "cs", name: "Čeština" },
    { code: "da", name: "Dansk" },
    { code: "de", name: "Deutsch" },
    { code: "el", name: "Ελληνικά" },
    { code: "en", name: "English" },
    { code: "es", name: "Español" },
    { code: "et", name: "Eesti" },
    { code: "eu", name: "Euskara" },
    { code: "fa", name: "فارسی" },
    { code: "fi", name: "Suomi" },
    { code: "fr", name: "Français" },
    { code: "gl", name: "Galego" },
    { code: "he", name: "עברית" },
    { code: "hi", name: "हिन्दी" },
    { code: "hr", name: "Hrvatski" },
    { code: "hu", name: "Magyar" },
    { code: "id", name: "Bahasa Indonesia" },
    { code: "it", name: "Italiano" },
    { code: "ja", name: "日本語" },
    { code: "ko", name: "한국어" },
    { code: "lt", name: "Lietuvių" },
    { code: "lv", name: "Latviešu" },
    { code: "nl", name: "Nederlands" },
    { code: "no", name: "Norsk" },
    { code: "pl", name: "Polski" },
    { code: "pt", name: "Português" },
    { code: "ro", name: "Română" },
    { code: "ru", name: "Русский" },
    { code: "sk", name: "Slovenčina" },
    { code: "sl", name: "Slovenščina" },
    { code: "sr", name: "Српски" },
    { code: "sv", name: "Svenska" },
    { code: "tr", name: "Türkçe" },
    { code: "uk", name: "Українська" },
    { code: "vi", name: "Tiếng Việt" },
    { code: "zh-CN", name: "简体中文" },
    { code: "zh-TW", name: "繁體中文" }
];

function getLanguageIndex(code) {
    for (var i = 0; i < languages.length; i++) {
        if (languages[i].code === code) {
            return i;
        }
    }
    return -1;
}

function getLanguageName(code) {
    var index = getLanguageIndex(code);
    return index === -1 ? code : languages[index].name;
}

// The language chosen in the settings or else the one of the phone, given as a
// locale name such as "es_ES", in the form TDLib expects
function getTargetLanguage(chosenLanguage, localeName) {
    if (chosenLanguage) {
        return chosenLanguage;
    }
    var localeParts = String(localeName).split(/[_.@-]/);
    var language = localeParts[0].toLowerCase();
    switch (language) {
    case "":
    case "c":
    case "posix":
        return "en";
    case "nb":
    case "nn":
        return "no";
    case "zh":
        return /TW|HK|MO|Hant/i.test(localeName) ? "zh-TW" : "zh-CN";
    }
    return language;
}

var linkRegExp = /(https?:\/\/|www\.|t\.me\/)\S+|[@#\/]\w+/gi;
// Letters of any script: the engine has no Unicode classes for regular expressions
var letterRegExp = /[A-Za-z\u00AA\u00B5\u00BA\u00C0-\u00D6\u00D8-\u00F6\u00F8-\u02AF\u0370-\u1FFF\u3041-\uD7FF\uF900-\uFDFD\uFE70-\uFEFC\uFF21-\uFFDC]/;

// The part of a message that can be translated as formattedText: its text or caption
function getTranslatableText(message) {
    if (!message || !message.content) {
        return null;
    }
    var formattedText = message.content["@type"] === "messageText" ? message.content.text : message.content.caption;
    if (!formattedText || !formattedText.text || !letterRegExp.test(formattedText.text.replace(linkRegExp, ""))) {
        return null;
    }
    return formattedText;
}

function copyObject(object) {
    var copy = {};
    for (var key in object) {
        copy[key] = object[key];
    }
    return copy;
}

// A copy of the message with the translation in place of its text or caption
function withTranslatedText(message, translatedText) {
    var newMessage = copyObject(message);
    newMessage.content = copyObject(message.content);
    newMessage.content[message.content["@type"] === "messageText" ? "text" : "caption"] = translatedText;
    return newMessage;
}

// The voice or video note of a message, i.e. what can be converted to text
function getSpeechNote(message) {
    var content = message ? message.content : null;
    if (!content) {
        return null;
    }
    switch (content["@type"]) {
    case "messageVoiceNote":
        return content.voice_note;
    case "messageVideoNote":
        return content.video_note;
    }
    return null;
}

function getTranscript(message) {
    var note = getSpeechNote(message);
    var result = note ? note.speech_recognition_result : null;
    return result && result["@type"] === "speechRecognitionResultText" ? result.text : "";
}
