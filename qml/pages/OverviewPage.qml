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
import QtQuick 2.6
import Sailfish.Silica 1.0
import Nemo.Notifications 1.0
import WerkWolf.GTgram 1.0
import "../components"
import "../js/twemoji.js" as Emoji
import "../js/functions.js" as Functions
import "../js/debug.js" as Debug

Page {
    id: overviewPage
    allowedOrientations: Orientation.All

    property bool initializationCompleted: false;
    property bool loading: true;
    property bool logoutLoading: false;
    property int connectionState: TelegramAPI.WaitingForNetwork
    property double ownUserId;
    property bool chatListCreated: false;

    // link handler:
    property string urlToOpen;
    property var chatToOpen: null; //null or [chatId, messageId]

    onStatusChanged: {
        if (status === PageStatus.Active && initializationCompleted && !chatListCreated && !logoutLoading) {
            updateContent();
        }
    }

    Connections {
        target: dBusAdaptor
        onPleaseOpenMessage: {
            Debug.log("[OverviewPage] Opening chat from external requested: ", chatId, messageId);
            // We open the chat only for now - as it's automatically positioned at the last read message
            // it's probably better as if the message itself is displayed in the overlay
            openChat(chatId, messageId);
        }
        onPleaseOpenUrl: {
            Debug.log("[OverviewPage] Opening URL requested: ", url);
            openUrl(url);
        }
    }

    Timer {
        id: chatListCreatedTimer
        interval: 100
        running: false
        repeat: false
        onTriggered: {
            overviewPage.chatListCreated = true;
            chatListView.scrollToTop();
            updateSecondaryContentTimer.start();
            var remainingInteractionHints = appSettings.remainingInteractionHints;
            Debug.log("Remaining interaction hints: " + remainingInteractionHints);
            if (remainingInteractionHints > 0) {
                interactionHintTimer.start();
                titleInteractionHint.opacity = 1.0;
                appSettings.remainingInteractionHints = remainingInteractionHints - 1;
            }
        }
    }

    Timer {
        id: openInitializationPageTimer
        interval: 0
        onTriggered: {
            pageStack.push(Qt.resolvedUrl("../pages/InitializationPage.qml"));
        }
    }
    Timer {
        id: updateSecondaryContentTimer
        interval: 600
        onTriggered: {
            chatListModel.calculateUnreadState();
            // Tells whether there is an archive to show a tab for
            tdLibWrapper.loadChatList(TelegramAPI.ChatListArchive);
            tdLibWrapper.getRecentStickers();
            tdLibWrapper.getInstalledStickerSets();
            tdLibWrapper.getContacts();
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingAllowCalls);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingAllowChatInvites);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingAllowFindingByPhoneNumber);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingAllowPeerToPeerCalls);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingShowBio);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingShowBirthdate);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingShowLinkInForwardedMessages);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingShowPhoneNumber);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingShowProfilePhoto);
            tdLibWrapper.getUserPrivacySettingRules(TelegramAPI.SettingShowStatus);
        }
    }

    // The selected tab: a chat list (TelegramAPI.ChatListMain, ChatListArchive or
    // the ID of a Telegram folder) and, within the main list, a chat category
    property int currentChatList: TelegramAPI.ChatListMain
    property string categoryFilter: ""

    // Telegram's own folders around the main list, in the order chosen there, then
    // the fixed categories and the archive
    property var chatTabs: {
        var tabs = [];
        var folders = tdLibWrapper.chatFolders;
        for (var i = 0; i < folders.length; i++) {
            tabs.push({ chatList: folders[i].id, category: "", label: folders[i].title });
        }
        tabs.splice(Math.min(tdLibWrapper.mainChatListPosition, tabs.length), 0,
                    { chatList: TelegramAPI.ChatListMain, category: "", label: qsTr("All") });
        tabs.push({ chatList: TelegramAPI.ChatListMain, category: "private", label: qsTr("Private") });
        tabs.push({ chatList: TelegramAPI.ChatListMain, category: "group", label: qsTr("Groups") });
        tabs.push({ chatList: TelegramAPI.ChatListMain, category: "channel", label: qsTr("Channels") });
        if (chatListModel.hasArchivedChats) {
            tabs.push({ chatList: TelegramAPI.ChatListArchive, category: "", label: qsTr("Archive") });
        }
        return tabs;
    }

    onChatTabsChanged: {
        for (var i = 0; i < chatTabs.length; i++) {
            if (isCurrentTab(chatTabs[i])) {
                // The folder may have been changed, get chats that are new in it
                loadCurrentChatList();
                return;
            }
        }
        // The folder was deleted or the last chat has left the archive
        selectTab({ chatList: TelegramAPI.ChatListMain, category: "" });
    }

    function isCurrentTab(tab) {
        return tab.chatList === currentChatList && tab.category === categoryFilter;
    }

    function selectTab(tab) {
        currentChatList = tab.chatList;
        categoryFilter = tab.category;
        loadCurrentChatList();
        chatListView.positionViewAtBeginning();
    }

    function loadCurrentChatList() {
        // TDLib loads the main list on its own
        if (currentChatList !== TelegramAPI.ChatListMain) {
            tdLibWrapper.loadChatList(currentChatList);
        }
    }

    ChatFolderModel {
        id: chatFolderModel
        sourceModel: chatListModel
        chatList: overviewPage.currentChatList
        category: overviewPage.categoryFilter
    }

    TextFilterModel {
        id: chatListProxyModel
        sourceModel: (chatSearchField.opacity > 0) ? chatFolderModel : null
        filterRoleName: "filter"
        filterText: chatSearchField.text
    }

    // Groups with topics open the topic the message is in
    function openChat(chatId, messageId) {
        if(chatListCreated && chatId) {
            Debug.log("[OverviewPage] Opening Chat: ", chatId);
            pageStack.pop(overviewPage, PageStackAction.Immediate);
            var chat = chatListModel.getById(chatId);
            var options = { "chatInformation" : chat };
            if (tdLibWrapper.showsForumTopics(chat) && messageId) {
                options.messageIdInTopicToOpen = String(messageId);
            }
            pageStack.push(Qt.resolvedUrl("../pages/" + Functions.getChatPage(chat)), options, PageStackAction.Immediate);
            chatToOpen = null;
        }
    }

    function openChatWithMessageId(chatId, messageId) {
        if(chatId && messageId) {
            chatToOpen = [chatId, messageId];
        }
        if(chatListCreated && chatToOpen && chatToOpen.length === 2) {
            Debug.log("[OverviewPage] Opening Chat: ", chatToOpen[0], "message ID: " + chatToOpen[1]);
            pageStack.pop(overviewPage, PageStackAction.Immediate);
            var chat = tdLibWrapper.getChat(chatToOpen[0]);
            pageStack.push(Qt.resolvedUrl("../pages/" + Functions.getChatPage(chat)), { "chatInformation" : chat, "messageIdToShow" : chatToOpen[1] }, PageStackAction.Immediate);
            chatToOpen = null;
        }
    }

    function openChatWithMessage(chatId, message) {
        if(chatId && message) {
            chatToOpen = [chatId, message];
        }
        if(chatListCreated && chatToOpen && chatToOpen.length === 2) {
            Debug.log("[OverviewPage] Opening Chat (with provided message): ", chatToOpen[0]);
            pageStack.pop(overviewPage, PageStackAction.Immediate);
            var chat = tdLibWrapper.getChat(chatToOpen[0]);
            pageStack.push(Qt.resolvedUrl("../pages/" + Functions.getChatPage(chat)), { "chatInformation" : chat, "messageToShow" : chatToOpen[1] }, PageStackAction.Immediate);
            chatToOpen = null;
        }
    }

    function openForumTopic(chatId, topicId) {
        pageStack.pop(overviewPage, PageStackAction.Immediate);
        pageStack.push(Qt.resolvedUrl("../pages/ForumTopicsPage.qml"), { "chatInformation" : tdLibWrapper.getChat(chatId), "topicIdToOpen" : topicId }, PageStackAction.Immediate);
    }

    function openUrl(url) {
        if(url && url.length > 0) {
            urlToOpen = url;
        }
        if(chatListCreated && urlToOpen && urlToOpen.length > 1) {
            Debug.log("[OverviewPage] Opening URL: ", urlToOpen);
            Functions.handleLink(urlToOpen);
            urlToOpen = "";
        }
    }

    function setPageStatus() {
        switch (overviewPage.connectionState) {
        case TelegramAPI.WaitingForNetwork:
            pageStatus.color = "red";
            pageHeader.title = qsTr("Waiting for network...");
            break;
        case TelegramAPI.Connecting:
            pageStatus.color = "gold";
            pageHeader.title = qsTr("Connecting to network...");
            break;
        case TelegramAPI.ConnectingToProxy:
            pageStatus.color = "gold";
            pageHeader.title = qsTr("Connecting to proxy...");
            break;
        case TelegramAPI.ConnectionReady:
            pageStatus.color = "green";
            pageHeader.title = qsTr("GTgram");
            break;
        case TelegramAPI.Updating:
            pageStatus.color = "lightblue";
            pageHeader.title = qsTr("Updating content...");
            break;
        }
    }

    function updateContent() {
        tdLibWrapper.getChats();
    }

    function initializePage() {
        overviewPage.handleAuthorizationState(true);
        overviewPage.connectionState = tdLibWrapper.getConnectionState();
        overviewPage.setPageStatus();
    }

    function handleAuthorizationState(isOnInitialization) {
        switch (tdLibWrapper.authorizationState) {
        case TelegramAPI.WaitPhoneNumber:
        case TelegramAPI.WaitCode:
        case TelegramAPI.WaitPassword:
        case TelegramAPI.WaitRegistration:
        case TelegramAPI.AuthorizationStateClosed:
            overviewPage.loading = false;
            overviewPage.logoutLoading = false;
            if(isOnInitialization) { // pageStack isn't ready on Component.onCompleted
                openInitializationPageTimer.start()
            } else {
                pageStack.push(Qt.resolvedUrl("../pages/InitializationPage.qml"));
            }
            break;
        case TelegramAPI.AuthorizationReady:
            loadingBusyIndicator.text = qsTr("Loading chat list...");
            overviewPage.loading = false;
            overviewPage.initializationCompleted = true;
            overviewPage.updateContent();
            break;
        case TelegramAPI.AuthorizationStateLoggingOut:
            if (logoutLoading) {
                Debug.log("Resources cleared already");
                return;
            }
            Debug.log("Logging out")
            overviewPage.initializationCompleted = false;
            overviewPage.loading = false;
            chatListCreatedTimer.stop();
            updateSecondaryContentTimer.stop();
            loadingBusyIndicator.text = qsTr("Logging out")
            overviewPage.logoutLoading = true;
            overviewPage.selectTab({ chatList: TelegramAPI.ChatListMain, category: "" });
            chatListModel.reset();
            break;
        default:
            // Nothing ;)
        }
    }

    function showChatSearch() {
        chatSearchField.focus = true;
        chatSearchField.opacity = 1.0;
        pageHeader.opacity = 0.0;
    }

    function resetFocus() {
        if (chatSearchField.text === "") {
            chatSearchField.opacity = 0.0;
            pageHeader.opacity = 1.0;
        }
        chatSearchField.focus = false;
        overviewPage.focus = true;
    }

    Connections {
        target: tdLibWrapper
        onAuthorizationStateChanged: {
            handleAuthorizationState(false);
        }
        onConnectionStateChanged: {
            overviewPage.connectionState = connectionState;
            setPageStatus();
        }
        onOwnUserIdFound: {
            overviewPage.ownUserId = parseInt(ownUserId);
        }
        onChatLastMessageUpdated: {
            if (!overviewPage.chatListCreated) {
                chatListCreatedTimer.restart();
            } else {
                chatListModel.calculateUnreadState();
            }
        }
        onChatOrderUpdated: {
            if (!overviewPage.chatListCreated) {
                chatListCreatedTimer.restart();
            } else {
                chatListModel.calculateUnreadState();
            }
        }
        onChatsReceived: {
            if(chats && chats.chat_ids && chats.chat_ids.length === 0) {
                chatListCreatedTimer.restart();
            }
        }
        onChatReceived: {
            var openAndSendStartToBot = chat["@extra"].indexOf("openAndSendStartToBot:") === 0
            if(chat["@extra"] === "openDirectly" || openAndSendStartToBot && chat.type["@type"] === "chatTypePrivate") {
                pageStack.pop(overviewPage, PageStackAction.Immediate)
                // if we get a new chat (no messages?), we can not use the provided data
                var chatinfo = tdLibWrapper.getChat(chat.id);
                var options = { "chatInformation" : chatinfo }
                if(openAndSendStartToBot) {
                    options.doSendBotStartMessage = true;
                    options.sendBotStartMessageParameter = chat["@extra"].substring(22);
                }
                pageStack.push(Qt.resolvedUrl("../pages/" + Functions.getChatPage(chatinfo)), options);
            }
        }
        onErrorReceived: {
            Functions.handleErrorMessage(code, message);
        }
        onCopyToDownloadsSuccessful: {
            appNotification.show(qsTr("Download of %1 successful.").arg(fileName), filePath);
        }

        onCopyToDownloadsError: {
            appNotification.show(qsTr("Download failed."));
        }
        onMessageLinkInfoReceived: {
            if (extra === "openDirectly") {
                if (messageLinkInfo.chat_id === 0) {
                    appNotification.show(qsTr("Unable to open link."));
                } else if (!messageLinkInfo.message && messageLinkInfo.topic_id && messageLinkInfo.topic_id.forum_topic_id) {
                    // A link to a topic, not to a message
                    openForumTopic(messageLinkInfo.chat_id, messageLinkInfo.topic_id.forum_topic_id);
                } else {
                    openChatWithMessage(messageLinkInfo.chat_id, messageLinkInfo.message);
                }
            }
        }
    }

    Component.onCompleted: {
        initializePage();
    }

    StateGroup {
        states: State {
            when: AndroidTheme.active
            PropertyChanges {
                target: chatSearchField
                color: AndroidTheme.headerInk
                placeholderColor: AndroidTheme.headerInkDimmed
            }
        }
    }

    IrisBackground {}
    AndroidBackground {}

    SilicaFlickable {
        id: overviewContainer
        contentHeight: parent.height
        contentWidth: parent.width
        anchors.fill: parent
        visible: !overviewPage.loading

        PullDownMenu {
            MenuItem {
                text: "Debug"
                visible: Debug.enabled
                onClicked: pageStack.push(Qt.resolvedUrl("../pages/DebugPage.qml"))
            }
            MenuItem {
                text: qsTr("About GTgram")
                onClicked: pageStack.push(Qt.resolvedUrl("../pages/AboutPage.qml"))
            }
            MenuItem {
                text: qsTr("Settings")
                onClicked: pageStack.push(Qt.resolvedUrl("../pages/SettingsPage.qml"))
            }
            MenuItem {
                text: qsTr("Search Chats")
                onClicked: pageStack.push(Qt.resolvedUrl("../pages/SearchChatsPage.qml"))
            }
            MenuItem {
                text: qsTr("New Chat")
                onClicked: pageStack.push(Qt.resolvedUrl("../pages/NewChatPage.qml"))
            }
        }

        Rectangle {
            // Title bar and tabs of the Android look
            width: parent.width
            height: categoryTabs.visible ? categoryTabs.y + categoryTabs.height : pageHeader.height
            visible: AndroidTheme.active
            color: AndroidTheme.header
        }

        AndroidMainHeader {
            anchors.fill: pageHeader
            visible: AndroidTheme.active && opacity > 0
            opacity: pageHeader.opacity
            title: pageHeader.title
            onMenuClicked: androidSideMenu.open = true
            onSearchClicked: overviewPage.showChatSearch()
        }

        PageHeader {
            id: pageHeader
            title: qsTr("GTgram")
            leftMargin: Theme.itemSizeMedium
            visible: opacity > 0 && !AndroidTheme.active
            Behavior on opacity { FadeAnimation {} }

            GlassItem {
                id: pageStatus
                width: Theme.itemSizeMedium
                height: Theme.itemSizeMedium
                color: "red"
                falloffRadius: 0.1
                radius: 0.2
                cache: false
                anchors.bottom: parent.bottom
            }

            MouseArea {
                anchors.fill: parent
                onClicked: overviewPage.showChatSearch()
            }

        }

        SearchField {
            id: chatSearchField
            visible: opacity > 0
            opacity: 0
            Behavior on opacity { FadeAnimation {} }
            width: parent.width
            height: pageHeader.height
            placeholderText: qsTr("Filter your chats...")
            canHide: text === ""

            onHideClicked: {
                resetFocus();
            }

            EnterKey.iconSource: "image://theme/icon-m-enter-close"
            EnterKey.onClicked: {
                resetFocus();
            }
        }

        ListView {
            id: categoryTabs
            anchors {
                top: pageHeader.bottom
                left: parent.left
                right: parent.right
            }
            height: Theme.itemSizeSmall
            visible: overviewPage.chatListCreated && !overviewPage.logoutLoading
            opacity: visible ? 1 : 0
            Behavior on opacity { FadeAnimation {} }
            orientation: ListView.Horizontal
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            model: overviewPage.chatTabs
            onModelChanged: showCurrentTab()

            function showCurrentTab() {
                for (var i = 0; i < overviewPage.chatTabs.length; i++) {
                    if (overviewPage.isCurrentTab(overviewPage.chatTabs[i])) {
                        positionViewAtIndex(i, ListView.Contain);
                    }
                }
            }

            delegate: BackgroundItem {
                id: tabItem
                property bool isCurrent: overviewPage.isCurrentTab(modelData)
                // Unread chats, only for the lists that have no other hint in the app
                property int unreadChats: modelData.chatList === TelegramAPI.ChatListMain
                                          ? 0 : (tdLibWrapper.chatListUnreadCounts[modelData.chatList] || 0)
                // Tabs share the width while they fit, and scroll once they don't
                width: Math.max(categoryTabs.width / overviewPage.chatTabs.length, tabContent.width + 2 * Theme.paddingLarge)
                height: categoryTabs.height
                onClicked: {
                    overviewPage.selectTab(modelData);
                    categoryTabs.positionViewAtIndex(index, ListView.Contain);
                }
                Row {
                    id: tabContent
                    anchors.centerIn: parent
                    spacing: Theme.paddingSmall
                    Label {
                        id: tabLabel
                        text: Emoji.emojify(Functions.enhanceHtmlEntities(modelData.label), font.pixelSize)
                        textFormat: Text.StyledText
                        font.pixelSize: TextSize.small
                        font.family: AndroidTheme.active ? AndroidTheme.fontFamily : Theme.fontFamily
                        font.bold: AndroidTheme.active
                        color: AndroidTheme.active ? (tabItem.isCurrent ? AndroidTheme.tabIndicator : AndroidTheme.headerInkDimmed)
                               : tabItem.isCurrent
                               ? Theme.highlightColor
                               : (tabItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor)
                    }
                    Label {
                        anchors.verticalCenter: tabLabel.verticalCenter
                        visible: tabItem.unreadChats > 0
                        text: Functions.formatUnreadCount(tabItem.unreadChats)
                        font.pixelSize: TextSize.extraSmall
                        color: AndroidTheme.active ? AndroidTheme.tabIndicator : Theme.highlightColor
                    }
                }
                Rectangle {
                    anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
                    width: parent.width * 0.55
                    height: 3
                    color: AndroidTheme.active ? AndroidTheme.tabIndicator : Theme.highlightColor
                    visible: tabItem.isCurrent
                }
            }
        }

        SilicaListView {
            id: chatListView
            anchors {
                top: categoryTabs.visible ? categoryTabs.bottom : pageHeader.bottom
                bottom: parent.bottom
                left: parent.left
                right: parent.right
            }
            clip: true
            opacity: (overviewPage.chatListCreated && !overviewPage.logoutLoading) ? 1 : 0
            Behavior on opacity { FadeAnimation {} }
            model: chatListProxyModel.sourceModel ? chatListProxyModel : chatFolderModel
            move: Transition {
                NumberAnimation { properties: "y"; duration: 200; easing.type: Easing.InOutCubic }
            }
            moveDisplaced: Transition {
                NumberAnimation { properties: "y"; duration: 200; easing.type: Easing.InOutCubic }
            }
            delegate: ChatListViewItem {
                ownUserId: overviewPage.ownUserId
                chatList: overviewPage.currentChatList
                isVerified: is_verified
                onClicked: {
                    pageStack.push(Qt.resolvedUrl("../pages/" + Functions.getChatPage(display)), {
                        chatInformation : display,
                        chatPicture: photo_small
                    })
                }
            }

            ViewPlaceholder {
                enabled: chatListView.count === 0
                text: chatListModel.count === 0 ? qsTr("You don't have any chats yet.") : qsTr("No matching chats found.")
                hintText: overviewPage.currentChatList === TelegramAPI.ChatListMain
                          ? qsTr("You can search public chats or create a new chat via the pull-down menu.") : ""
            }

            VerticalScrollDecorator {}
        }

        Column {
            width: parent.width
            spacing: Theme.paddingMedium
            anchors.verticalCenter: chatListView.verticalCenter

            opacity: overviewPage.chatListCreated && !overviewPage.logoutLoading ? 0 : 1
            Behavior on opacity { FadeAnimation {} }
            visible: !overviewPage.chatListCreated || overviewPage.logoutLoading

            BusyLabel {
                    id: loadingBusyIndicator
                    running: true
            }
        }
    }

    AndroidFloatingButton {
        anchors {
            right: parent.right
            rightMargin: Theme.horizontalPageMargin
            bottom: parent.bottom
            bottomMargin: Theme.horizontalPageMargin
        }
        visible: AndroidTheme.active && chatListView.opacity === 1
        onClicked: pageStack.push(Qt.resolvedUrl("../pages/NewChatPage.qml"))
    }

    AndroidSideMenu {
        id: androidSideMenu
        entries: [
            { name: "newChat", icon: "icon-m-edit", text: qsTr("New Chat") },
            { name: "searchChats", icon: "icon-m-search", text: qsTr("Search Chats") },
            { name: "savedMessages", icon: "icon-m-favorite", text: qsTr("Saved Messages") },
            { name: "settings", icon: "icon-m-setting", text: qsTr("Settings") },
            { name: "about", icon: "icon-m-about", text: qsTr("About GTgram") }
        ]
        onEntryClicked: {
            switch (name) {
            case "newChat":
                pageStack.push(Qt.resolvedUrl("../pages/NewChatPage.qml"));
                break;
            case "searchChats":
                pageStack.push(Qt.resolvedUrl("../pages/SearchChatsPage.qml"));
                break;
            case "savedMessages":
                tdLibWrapper.createPrivateChat(tdLibWrapper.getUserInformation().id, "openDirectly");
                break;
            case "settings":
                pageStack.push(Qt.resolvedUrl("../pages/SettingsPage.qml"));
                break;
            case "about":
                pageStack.push(Qt.resolvedUrl("../pages/AboutPage.qml"));
                break;
            }
        }
    }

    Timer {
        id: interactionHintTimer
        running: false
        interval: 4000
        onTriggered: {
            titleInteractionHint.opacity = 0.0;
        }
    }

    InteractionHintLabel {
        id: titleInteractionHint
        text: qsTr("Tap on the title bar to filter your chats")
        visible: opacity > 0
        invert: true
        anchors.fill: parent
        Behavior on opacity { FadeAnimation {} }
        opacity: 0
    }

}
