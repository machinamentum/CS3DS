#include "GameStateLobby.h"
#include "TouchUI.h"

GameStateLobby::GameStateLobby(GameApp* parent): GameState(parent)
{
#ifdef _3DS
	mTouchHit = TOUCH_HIT_NONE;
	mTouchDownY = 0;
	mTouchDragStartScroll = 0;
	mTouchDragging = false;
	mTouchWasSelected = false;
#endif
}

GameStateLobby::~GameStateLobby()
{

}


void GameStateLobby::Create()
{
	gLogout = false;

	mGuiController = new JGuiController(100,this);
	if (mGuiController) {
		mGuiController->Add(new MenuItem(STAGE_SERVERS, gFont, "servers", SCREEN_WIDTH-20, 130, TYPE_MAIN, JGETEXT_RIGHT, true));
		mGuiController->Add(new MenuItem(STAGE_FRIENDS, gFont, "friends", SCREEN_WIDTH-20, 155, TYPE_MAIN, JGETEXT_RIGHT));
		mGuiController->Add(new MenuItem(STAGE_NEWS, gFont, "news", SCREEN_WIDTH-20, 180, TYPE_MAIN, JGETEXT_RIGHT));
		mGuiController->Add(new MenuItem(STAGE_HELP, gFont, "help", SCREEN_WIDTH-20, 205, TYPE_MAIN, JGETEXT_RIGHT));
		mGuiController->Add(new MenuItem(-1, gFont, "logout", SCREEN_WIDTH-20, 230, TYPE_MAIN, JGETEXT_RIGHT));
	}

	mPingSocket = new Socket();

	mIsPinging = false;
	mPingTimer = 0.0f;
	mPingIndex = 0;
	mMaxPing = 200;
	mHasRequestedPing = false;

	mStage = STAGE_MENU;
	mServersStage = SERVERSSTAGE_SERVERS;
	mFriendsStage = FRIENDSSTAGE_FRIENDS;

	mServersListBox = new ListBox(0,51,SCREEN_WIDTH,171,20,8);
	mFavoritesListBox = new ListBox(0,51,SCREEN_WIDTH,171,20,8);
	mPingListBox = mServersListBox;

	mFriendsListBox = new ListBox(0,51,SCREEN_WIDTH,171,20,8);
	mPlayersListBox = new ListBox(0,51,SCREEN_WIDTH,171,20,8);
	mNewsTextBox = new ListBox(0,35,SCREEN_WIDTH,205,15,13,TYPE_TEXT);
	mHelpTextBox = new ListBox(0,35,SCREEN_WIDTH,205,15,13,TYPE_TEXT);
	mHelpTextBox->AddText(helptext);

	mPlayerInfoTextBox = new ListBox(260,55,220,185,15,12,TYPE_TEXT);

	mHasReceivedServers = false;
	mHasReceivedFriends = false;
	mHasReceivedPlayers = false;

	mCurrentPlayerInfo = NULL;
	mHasReceivedInfo = false;

	mUpdateTimer = 0.0f;

	mFavoritesCounter = 0;
	LoadFavorites();
}


void GameStateLobby::Destroy()
{
	if (mGuiController)
		delete mGuiController;

}


void GameStateLobby::Start()
{
	mRenderer->EnableVSync(true);

	//gHttpManager->Connect("127.0.0.1","localhost",8080);
	//gHttpManager->Connect("74.125.53.141","cspsp.appspot.com",80);

	if (mLatestNewsLines.size() == 0) {
		char decoding[2000];
		gHttpManager->SendRequest(DecodeText(decoding,"148210202219216146205216210208164208206209206216162149"));
			// /news.html?limit=1
		strcpy(decoding,"");
	}

	gKills = gKills2/7;
	gDeaths = gDeaths2/7;
	/*char decoding[2000];
	char data[256];
	sprintf(data,DecodeText(decoding,"208201222161138215139207206208209215162137201138201201198216205215162137201138216201216215206211211161138215"),gKey,gKills,gDeaths,gSessionKey);
		// key=%s&kills=%d&deaths=%d&session=%s
	strcpy(decoding,"");
	gHttpManager->SendRequest("/accounts/update.html",data,REQUEST_POST);*/

	//mUpdateTimer = 0.0f;

	mInfoX = -400.0f;
#ifdef _3DS
	mTouchHit = TOUCH_HIT_NONE;
	mTouchDragging = false;
	mTouchWasSelected = false;
#endif

	mPlayerInfoIconTexture = mRenderer->CreateTexture(10,10);
	mPlayerInfoIconQuad = new JQuad(mPlayerInfoIconTexture,0,0,10,10);
}


void GameStateLobby::End()
{
	mRenderer->EnableVSync(false);

	gHttpManager->ClearRequests();
	SocketClose(mPingSocket);

	//mIsPinging = false;

	if (mStage == STAGE_MENU || gLogout) {
		WlanTerm();
		mStage = STAGE_MENU;
		mServersStage = SERVERSSTAGE_SERVERS;
		mServers.clear();
		
		for (int i=0; i<mLatestNewsLines.size(); i++) {
			delete mLatestNewsLines[i];
		}
		mLatestNewsLines.clear();

		mServersListBox->Clear();
		//mFavoritesListBox->Clear();
		mNewsTextBox->Clear();
		mFriendsListBox->Clear();
		mPlayersListBox->Clear();

		mCurrentPlayerInfo = NULL;

		mNewsTextBox->SetIndices(0,0);

		mGuiController->SetCurr(0);
	}
}


void GameStateLobby::Update(float dt)
{
	char decoding[2000];
	if (strcmp(gName,DecodeText(decoding,gEncodedName)) != 0 || strcmp(gDisplayName,DecodeText(decoding,gEncodedDisplayName)) != 0) {
		gLogout = true;
	}
	strcpy(decoding,"");

	if (gReconnect) {
		mParent->SetNextState(GAME_STATE_ONLINE);
		return;
	}
	if (gLogout) {
		mParent->SetNextState(GAME_STATE_MENU);
		return;
	}

#ifdef _3DS
	if (DUAL_SCREEN()) {
		UpdateTouch();
	}
#endif

	if (mEngine->GetButtonClick(PSP_CTRL_CIRCLE)) {
		if (mStage == STAGE_MENU) {
			//mParent->SetNextState(GAME_STATE_MENU);
			//return;
		}
		else if (mStage == STAGE_PLAYERINFO) {
			mStage = STAGE_FRIENDS;
		}
		else {
			mStage = STAGE_MENU;
		}
	}

	mUpdateTimer += dt;
	if (mUpdateTimer > UPDATETIME) {
		mUpdateTimer = 0.0f;
		gKills = gKills2/7;
		gDeaths = gDeaths2/7;
		char decoding[2000];
		char data[2000];
		sprintf(data,DecodeText(decoding,"208201222161138215139207206208209215162137201138201201198216205215162137201138216201216215206211211161138215"),gKey,gKills,gDeaths,gSessionKey);
			// key=%s&kills=%d&deaths=%d&session=%s
		strcpy(decoding,"");
		gHttpManager->SendRequest("/accounts/update.html",data,REQUEST_POST);
	}

	if (mStage == STAGE_MENU) {
		mInfoX *= 0.75f;
		int i = mGuiController->GetCurr();
		mGuiController->Update(dt);
		if (i != mGuiController->GetCurr()) {
			mInfoX = -400.0f;
		}
	}
	else if (mStage == STAGE_NEWS) {
		mNewsTextBox->Update(dt);
	}
	else if (mStage == STAGE_SERVERS) {
		if (mEngine->GetButtonClick(PSP_CTRL_LTRIGGER)) {
			mServersStage--;
			if (mServersStage < 0) {
				mServersStage = SERVERSSTAGE_FAVORITES;
			}
		}
		if (mEngine->GetButtonClick(PSP_CTRL_RTRIGGER)) {
			mServersStage++;
			if (mServersStage > SERVERSSTAGE_FAVORITES) {
				mServersStage = 0;
			}
		}

		ListBox *mListBox = NULL;
		if (mServersStage == SERVERSSTAGE_SERVERS) {
			mListBox = mServersListBox;
		}
		else if (mServersStage == SERVERSSTAGE_FAVORITES) {
			mListBox = mFavoritesListBox;
		}

		if (mEngine->GetButtonClick(PSP_CTRL_TRIANGLE)) {
			//if (!mIsPinging) {
				PingServers(mServersStage);
			//}
		}

		if (mServersStage == SERVERSSTAGE_SERVERS) {
			if (mEngine->GetButtonClick(PSP_CTRL_SELECT)) {
				mServers.clear();
				mServersListBox->Clear();
				mHasReceivedServers = false;
				mIsPinging = false;
				char decoding[2000];
				char request[2000];
				sprintf(request,DecodeText(decoding,"148215202214219201215215148208206215217215202214219201215215147204217209209"));
					// /servers/listservers.html
				strcpy(decoding,"");
				gHttpManager->SendRequest(request);
			}
			if (mEngine->GetButtonClick(PSP_CTRL_SQUARE)) {
				ServerItem *item = (ServerItem*)mServersListBox->GetItem();
				if (item) {
					bool exists = false;
					for (int i=0; i<mFavorites.size(); i++) {
						if (strcmp(item->info.ip,mFavorites[i].ip) == 0 && item->info.port == mFavorites[i].port) {
							exists = true;
						}
					}
					if (!exists) {
						mFavorites.push_back(item->info);
						mFavorites.back().id = mFavoritesCounter++;
						mFavoritesListBox->AddItem(new ServerItem(item->info));
						FILE* file = fopen("data/favorites.txt","a+");
						if (file != NULL) {
							fseek(file,-3,SEEK_END);
							int c1 = fgetc(file);
							int c2 = fgetc(file);
							if (c1 != '\r' || c2 != '\n') {
								fputs("\r\n",file);
							}
							fseek(file,0,SEEK_END);
							fprintf(file,"%s:%i\r\n",item->info.ip,item->info.port);
							fclose(file);
						}
					}
				}
			}
		}
		else if (mServersStage == SERVERSSTAGE_FAVORITES) {
			if (mEngine->GetButtonClick(PSP_CTRL_SQUARE)) {
				ServerItem *item = (ServerItem*)mFavoritesListBox->GetItem();
				if (item) {
					for (int i=0; i<mFavorites.size(); i++) {
						if (strcmp(item->info.ip,mFavorites[i].ip) == 0 && item->info.port == mFavorites[i].port) {
							mFavorites.erase(mFavorites.begin()+i);
							break;
						}
					}
					mFavoritesListBox->RemoveItem(item);

					FILE* file = fopen("data/favorites.txt","w");
					if (file != NULL) {
						for (int i=0; i<mFavorites.size(); i++) {
							fprintf(file,"%s:%i\r\n",mFavorites[i].ip,mFavorites[i].port);
						}
						fclose(file);
					}
				}
			}
		}

		if (mEngine->GetButtonClick(PSP_CTRL_CROSS)) {
			ServerItem *item = (ServerItem*)mListBox->GetItem();
			if (item) {
				char decoding[2000];
				if (strcmp(gName,DecodeText(decoding,gEncodedName)) != 0 || strcmp(gDisplayName,DecodeText(decoding,gEncodedDisplayName)) != 0) {
					mParent->SetNextState(GAME_STATE_MENU);
					return;
				}
				strcpy(decoding,"");

				gServerName = item->info.name;
				gServerIP = item->info.ip;
				gServerPort = item->info.port;
				mParent->SetNextState(GAME_STATE_ONLINE);
				return;
			}
		}

		int prevServer = mListBox->mItemIndex;
		mListBox->Update(dt);
#ifdef _3DS
		if (DUAL_SCREEN() && mListBox->mItemIndex != prevServer) {
			if (mListBox->mItemIndex < mListBox->mScrollIndex) {
				mListBox->mScrollIndex = mListBox->mItemIndex;
			}
			else if (mListBox->mItemIndex >= mListBox->mScrollIndex + 5) {
				mListBox->mScrollIndex = mListBox->mItemIndex - 4;
			}
		}
#endif

		if (mIsPinging) {
			mPingTimer += dt;
			if (mPingList->size() > mPingIndex) {
				if ((*mPingList)[mPingIndex].ping != MAXPING) { // already pinged this server
					mPingIndex++;
				}
				else {
					if (!mHasRequestedPing) {
						SocketConnectUdp(mPingSocket,(*mPingList)[mPingIndex].ip,(*mPingList)[mPingIndex].port);
						Packet packet = Packet();
						packet.WriteInt8(NETVERSION);
						packet.WriteInt8(SERVERINFO);
						packet.WriteInt16((*mPingList)[mPingIndex].id);
						SocketSendUdp(mPingSocket,packet.Data(),packet.Length());
						mHasRequestedPing = true;
					}

					char buffer[4096];
					int n;
					n = SocketRecv(mPingSocket,buffer,4096);
					if (n > 0) {
						Packet recvpacket = Packet(buffer,n);
						if (recvpacket.ReadInt8() == NETVERSION) {
							if (recvpacket.ReadInt8() == SERVERINFO) {
								int id = recvpacket.ReadInt16();
								ServerInfo* server = NULL;
								for (int i=0; i<mPingList->size(); i++) {
									if (id == (*mPingList)[i].id) {
										server = &(*mPingList)[i];
										break;
									}
								}

								if (server != NULL && server->ping == MAXPING) {
									recvpacket.ReadChar(server->name,127);
									recvpacket.ReadChar(server->map,32);
									server->numPlayers = recvpacket.ReadInt8();
									server->numMaxPlayers = recvpacket.ReadInt8();
									server->ping = (int)mPingTimer;
									
									mPingListBox->AddItem(new ServerItem(*server));
									
									SocketClose(mPingSocket);

									mPingIndex++;

									mHasRequestedPing = false;
									mPingTimer = 0.0f;
								}
							}	
						}
					}
					else {
						if (mPingTimer > mMaxPing) {
							SocketClose(mPingSocket);
							(*mPingList)[mPingIndex].ping = MAXPING;
						
							mPingIndex++;

							mHasRequestedPing = false;
							mPingTimer = 0.0f;
						}
					}
				}
			}
			else {
				mPingIndex = 0;
				if (mMaxPing >= MAXPING) {
					mIsPinging = false;
					std::sort(mPingList->begin(),mPingList->end(),SortByPing());
					mPingListBox->Sort(ServerItem::Compare);
				}
				else {
					mMaxPing = MAXPING;
				}
			}
		}
	}
	else if (mStage == STAGE_FRIENDS) {
		if (mEngine->GetButtonClick(PSP_CTRL_LTRIGGER)) {
			mFriendsStage--;
			if (mFriendsStage < 0) {
				mFriendsStage = FRIENDSSTAGE_PLAYERS;
			}
		}
		if (mEngine->GetButtonClick(PSP_CTRL_RTRIGGER)) {
			mFriendsStage++;
			if (mFriendsStage > FRIENDSSTAGE_PLAYERS) {
				mFriendsStage = 0;
			}
		}

		if (mFriendsStage == FRIENDSSTAGE_FRIENDS) {
			if (mEngine->GetButtonClick(PSP_CTRL_SELECT)) {
				mFriendsListBox->Clear();
				mHasReceivedFriends = false;
				char decoding[2000];
				char request[2000];
				sprintf(request,DecodeText(decoding,"148197200199212217211216216147209205216216203214206201211200216146205216210208164207202221162137216"),gKey);
					// /accounts/listfriends.html?key=%s
				strcpy(decoding,"");
				gHttpManager->SendRequest(request);
			}
			if (mEngine->GetButtonClick(PSP_CTRL_SQUARE)) {
				PlayerItem *item = (PlayerItem*)mFriendsListBox->GetItem();
				if (item != NULL) {
					char decoding[2000];
					char data[2000];
					sprintf(data,DecodeText(decoding,
						"208201222161138215139202215205202210201207202221162137216138216201216215206211211161138215"),
						gKey,item->info.key,gSessionKey);
						// key=%s&friendkey=%s

					strcpy(decoding,"");
					gHttpManager->SendRequest("/accounts/deletefriend.html",data,REQUEST_POST);
					
					if (mCurrentPlayerInfo == &item->info) {
						mCurrentPlayerInfo = NULL;
					}
					mFriendsListBox->RemoveItem(item);
				}
			}
		}
		else if (mFriendsStage == FRIENDSSTAGE_PLAYERS) {
			if (mEngine->GetButtonClick(PSP_CTRL_SELECT)) {
				mPlayersListBox->Clear();
				mHasReceivedPlayers = false;
				char decoding[2000];
				char request[2000];
				sprintf(request,DecodeText(decoding,"148197200199212217211216216147209205216216213208198221202214216146205216210208"));
					// /accounts/listplayers.html
				strcpy(decoding,"");
				gHttpManager->SendRequest(request);
			}
			if (mEngine->GetButtonClick(PSP_CTRL_SQUARE)) {
				PlayerItem *item = (PlayerItem*)mPlayersListBox->GetItem();
				if (item != NULL) {
					char *key = item->info.key;
					bool exists = false;
					for (int i=0; i<mFriendsListBox->mItems.size(); i++) {
						char *key2 = ((PlayerItem*)mFriendsListBox->mItems[i])->info.key;
						if (strcmp(key,key2) == 0) {
							exists = true;
							break;
						}
					}
					if (!exists) {
						mFriendsListBox->AddItem(new PlayerItem(item->info));
						mFriendsListBox->Sort(PlayerItem::Compare);
						
						char decoding[2000];
						char data[2000];
						sprintf(data,DecodeText(decoding,
							"208201222161138215139202215205202210201207202221162137216138216201216215206211211161138215"),
							gKey,item->info.key,gSessionKey);
							// key=%s&friendkey=%s&session=%s
						strcpy(decoding,"");
						gHttpManager->SendRequest("/accounts/addfriend.html",data,REQUEST_POST);
					}
				}
			}
		}

		ListBox *listBox = NULL;
		if (mFriendsStage == FRIENDSSTAGE_FRIENDS) {
			listBox = mFriendsListBox;
		}
		else if (mFriendsStage == FRIENDSSTAGE_PLAYERS) {
			listBox = mPlayersListBox;
		}

		if (mEngine->GetButtonClick(PSP_CTRL_CROSS)) {
			PlayerItem *item = (PlayerItem*)listBox->GetItem();
			if (item != NULL) {
				mCurrentPlayerInfo = &item->info;
				mHasReceivedInfo = false;
				char decoding[2000];
				char request[2000];
				sprintf(request,DecodeText(decoding,"148197200199212217211216216147204201217205211202212146205216210208164207202221162137216"),mCurrentPlayerInfo->key);
					// /accounts/getinfo.html?key=%s
				strcpy(decoding,"");
				gHttpManager->SendRequest(request);
				mStage = STAGE_PLAYERINFO;
			}
		}

		int prevFriend = listBox->mItemIndex;
		listBox->Update(dt);
#ifdef _3DS
		if (DUAL_SCREEN() && listBox->mItemIndex != prevFriend) {
			if (listBox->mItemIndex < listBox->mScrollIndex) {
				listBox->mScrollIndex = listBox->mItemIndex;
			}
			else if (listBox->mItemIndex >= listBox->mScrollIndex + 5) {
				listBox->mScrollIndex = listBox->mItemIndex - 4;
			}
		}
#endif
	}
	else if (mStage == STAGE_HELP) {
		mHelpTextBox->Update(dt);
	}
	else if (mStage == STAGE_PLAYERINFO) {
		if (mCurrentPlayerInfo != NULL) {
			mPlayerInfoTextBox->Update(dt);
		
			if (mEngine->GetButtonClick(PSP_CTRL_CROSS)) {
				if (mHasReceivedInfo && mPlayerInfoServerPort != -1) {
					if (strcmp(gName,DecodeText(decoding,gEncodedName)) != 0 || strcmp(gDisplayName,DecodeText(decoding,gEncodedDisplayName)) != 0) {
						mParent->SetNextState(GAME_STATE_MENU);
						return;
					}
					strcpy(decoding,"");
					gServerName = "";//(*mList)[*index].name;
					gServerIP = mPlayerInfoServerIp;
					gServerPort = mPlayerInfoServerPort;
					mParent->SetNextState(GAME_STATE_ONLINE);
					return;
				}
			}
		}
	}

	gHttpManager->Update(dt);
	char buffer[8192];
	int size = gHttpManager->GetResponse(buffer);
	if (size > 0) {
		if (strstr(buffer,"LATESTNEWS")) {
			if (LoadLatestNews(buffer)) {
			}
		}
		else if (strstr(buffer,"NEWS")) {
			if (LoadNews(buffer)) {
			}
		}
		else if (strstr(buffer,"SERVERS")) {
			if (LoadServers(buffer)) {
			}
		}
		else if (strstr(buffer,"FRIENDS")) {
			if (LoadFriends(buffer)) {
			}
		}
		else if (strstr(buffer,"PLAYERS")) {
			if (LoadPlayers(buffer)) {
			}
		}
		else if (strstr(buffer,"GETINFO")) {
			if (LoadPlayerInfo(buffer)) {
			}
		}
		else if (strstr(buffer,"UPDATE")) {
			char* s;
			s = strstr(buffer,"UPDATE");
			s += strlen("UPDATE") + 2;
			if (*s == '1') { //suspended
				mParent->SetNextState(GAME_STATE_MENU);
				return;
			}
		}
		//delete buffer;
	}
}


void GameStateLobby::Render()
{
	mRenderer->RenderQuad(gBgQuad, 0.0f, 0.0f);
	gFont->SetBase(0);
	gFont->SetColor(ARGB(255,255,255,255));
	gFont->SetScale(0.75f);

	if (mStage == STAGE_MENU) {
		gFont->SetColor(ARGB(255,200,200,200));
		gFont->SetScale(0.6f);
		char buffer[128];
		sprintf(buffer,"%.2f",VERSION);
		gFont->DrawString(buffer,SCREEN_WIDTH-4,SCREEN_HEIGHT-12,JGETEXT_RIGHT);

		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.75f);

		//gFont->DrawString("[X] Select     [O] Return to Menu", SCREEN_WIDTH_2, SCREEN_HEIGHT-20, JGETEXT_CENTER);

		//char buffer[128];
		sprintf(buffer,"%s!",gDisplayName);
		gFont->DrawShadowedString("Welcome to CSPSP online,",15,15);
		mRenderer->RenderQuad(gIconQuad,15,32);
		gFont->DrawShadowedString(buffer,30,30);

		mRenderer->DrawLine(85,60,85,115,ARGB(255,255,255,255));
		gFont->DrawShadowedString("Kills",75,65,JGETEXT_RIGHT);
		gFont->DrawShadowedString("Deaths",75,80,JGETEXT_RIGHT);
		gFont->DrawShadowedString("Ratio",75,95,JGETEXT_RIGHT);

		if (gKills != -1 || gDeaths != -1) {
			sprintf(buffer,"%d",gKills);
			gFont->DrawShadowedString(buffer,95,65);
			sprintf(buffer,"%d",gDeaths);
			gFont->DrawShadowedString(buffer,95,80);
			float ratio = 1.0f;
			if (gDeaths != 0) {
				ratio = (float)gKills/gDeaths;
			}
			sprintf(buffer,"%.2f",ratio);
			gFont->DrawShadowedString(buffer,95,95);
		}
		else {
			gFont->SetColor(ARGB(255,175,175,175));
			gFont->DrawShadowedString("-",95,65);
			gFont->DrawShadowedString("-",95,80);
			gFont->DrawShadowedString("-",95,95);
			gFont->SetColor(ARGB(255,255,255,255));
		}


		mRenderer->FillRect(220,15,260-15,100,ARGB(150,0,0,0));

		sprintf(buffer,"%s","Latest News");
		for (int i=0; i<strlen(buffer); i++) {
			char letter[2];
			sprintf(letter,"%c",buffer[i]);
			gFont->DrawString(letter,SCREEN_WIDTH-20-3,18+8*i,JGETEXT_CENTER);
		}
		//gFont->DrawString("Latest News",SCREEN_WIDTH-20,22,JGETEXT_RIGHT);
	
		if (mLatestNewsLines.size() > 0) {
			for (int i=0; i<mLatestNewsLines.size(); i++) {
				if (i == 6) break;
				gFont->DrawShadowedString(mLatestNewsLines[i],220+5,22+15*i);
			}
		}
		else {
			gFont->DrawShadowedString("Loading...",220+5,22);
		}

		int i = mGuiController->GetCurr();
		char info[256];
		if (i == 0) {
			strcpy(info,"Join a server to start playing!");
		}
		else if (i == 1) {
			strcpy(info,"Add other players to your friends list");
		}
		else if (i == 2) {
			strcpy(info,"View recent news about CSPSP");
		}
		else if (i == 3) {
			strcpy(info,"Need help?");
		}
		else if (i == 4) {
			strcpy(info,"Logout and return to the main menu");
		}
		else {
			strcpy(info,"");
		}

#ifdef _3DS
		if (DUAL_SCREEN()) {
			mRenderer->FillRect(0, 148, SCREEN_WIDTH, 34, ARGB(160,0,0,0));
			mRenderer->DrawLine(0, 148, SCREEN_WIDTH, 148, ARGB(140,255,255,255));
			mRenderer->DrawLine(0, 182, SCREEN_WIDTH, 182, ARGB(140,255,255,255));
			gFont->SetScale(0.85f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString(info, SCREEN_WIDTH_2 + mInfoX, 158, JGETEXT_CENTER);

			gFont->SetScale(0.75f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("Official Website: http://cspsp.appspot.com", 5, SCREEN_HEIGHT-15);
			return;
		}
#endif

		mRenderer->FillRect(0,128,SCREEN_WIDTH,125,ARGB(100,0,0,0));
		mRenderer->FillRect(0,128+i*25,SCREEN_WIDTH,25,ARGB(255,0,0,0));
		mGuiController->Render();

		gFont->SetScale(0.75f);
		gFont->SetColor(ARGB(255,255,255,255));

		gFont->DrawString(info,10+mInfoX,133+i*25);

		//gFont->SetScale(0.7f);
		gFont->SetColor(ARGB(255,255,255,255));
		gFont->DrawShadowedString("Official Website: http://cspsp.appspot.com", 5, SCREEN_HEIGHT-15);
	}
	else if (mStage == STAGE_NEWS) {
		mRenderer->FillRect(0,35,SCREEN_WIDTH,205,ARGB(100,0,0,0));

		gFont->DrawShadowedString("[O] Return to Online Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);

		gFont->SetScale(1.0f);
		//gFont->SetColor(ARGB(255,255,255,0));
		gFont->DrawShadowedString("News",20,10);

		gFont->SetScale(0.75f);
		if (!mNewsTextBox->IsEmpty()) {
			mNewsTextBox->Render();
		}
		else {
			gFont->DrawShadowedString("Retrieving news updates...", 30, 40);
		}
	}
	else if (mStage == STAGE_SERVERS) {
#ifdef _3DS
		if (DUAL_SCREEN()) {
			mRenderer->FillRect(0, 35, SCREEN_WIDTH, 195, ARGB(140,0,0,0));
			gFont->SetScale(1.0f);
			gFont->SetColor(ARGB(255,255,200,0));
			gFont->DrawShadowedString((mServersStage == SERVERSSTAGE_SERVERS) ? "Online Servers" : "Favorite Servers", 20, 10);

			ListBox *lb = (mServersStage == SERVERSSTAGE_SERVERS) ? mServersListBox : mFavoritesListBox;
			ServerItem *sel = (ServerItem*)lb->GetItem();

			gFont->SetScale(0.8f);
			gFont->SetColor(ARGB(255,255,255,255));
			if (mServersStage == SERVERSSTAGE_SERVERS && !mHasReceivedServers) {
				gFont->DrawShadowedString("Retrieving server list...", SCREEN_WIDTH_2, 110, JGETEXT_CENTER);
			}
			else if (sel == NULL) {
				gFont->SetColor(ARGB(255,180,180,180));
				gFont->DrawShadowedString((mServersStage == SERVERSSTAGE_SERVERS) ? "No servers" : "No favorites", SCREEN_WIDTH_2, 110, JGETEXT_CENTER);
			}
			else {
				char buf[256];
				gFont->SetScale(1.0f);
				gFont->SetColor(ARGB(255,255,255,255));
				gFont->DrawShadowedString(sel->info.name, 24, 52);

				mRenderer->DrawLine(24, 76, SCREEN_WIDTH - 24, 76, ARGB(140,255,255,255));

				gFont->SetScale(0.8f);
				gFont->SetColor(ARGB(255,180,180,180));
				gFont->DrawShadowedString("Map:", 24, 90);
				gFont->DrawShadowedString("Players:", 24, 112);
				gFont->DrawShadowedString("Ping:", 24, 134);
				gFont->DrawShadowedString("Address:", 24, 156);

				gFont->SetColor(ARGB(255,255,255,255));
				gFont->DrawShadowedString(sel->info.map, 110, 90);
				sprintf(buf, "%i / %i", sel->info.numPlayers, sel->info.numMaxPlayers);
				gFont->DrawShadowedString(buf, 110, 112);
				if (sel->info.ping == MAXPING) strcpy(buf, "???");
				else sprintf(buf, "%i ms", sel->info.ping);
				gFont->DrawShadowedString(buf, 110, 134);
				sprintf(buf, "%s:%i", sel->info.ip, sel->info.port);
				gFont->DrawShadowedString(buf, 110, 156);
			}

			if (mPingList->size() > 0 && mIsPinging) {
				gFont->SetScale(0.7f);
				gFont->SetColor(ARGB(255,200,200,200));
				gFont->DrawShadowedString("Pinging servers...", SCREEN_WIDTH_2, 194, JGETEXT_CENTER);
				mRenderer->FillRect(SCREEN_WIDTH_2-100, 212, 200, 5, ARGB(255,100,100,100));
				mRenderer->FillRect(SCREEN_WIDTH_2-100, 212, 200*((float)mPingIndex/(float)mPingList->size()), 5, ARGB(255,255,200,0));
			}

			gFont->SetScale(0.7f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("[Touch/A] Connect   [L/R] Tabs   [B] Back", SCREEN_WIDTH_2, SCREEN_HEIGHT_F - 20, JGETEXT_CENTER);
			return;
		}
#endif
		gFont->SetScale(0.75f);
		gFont->DrawShadowedString("< [L]",10,10,JGETEXT_LEFT);
		gFont->DrawShadowedString("[R] >",SCREEN_WIDTH-10,10,JGETEXT_RIGHT);

		mRenderer->FillRect(0,30,SCREEN_WIDTH,5,ARGB(100,0,0,0));
		mRenderer->FillRect(0,35,SCREEN_WIDTH,187,ARGB(100,0,0,0));
		//mRenderer->FillRect(0,35+175,SCREEN_WIDTH,30,ARGB(175,0,0,0));

		gFont->DrawShadowedString("name",20,35);
		gFont->DrawShadowedString("map",225,35);
		gFont->DrawShadowedString("players",350,35);
		gFont->DrawShadowedString("ping",SCREEN_WIDTH-30,35,JGETEXT_RIGHT);
		mRenderer->DrawLine(0,50,SCREEN_WIDTH,50,ARGB(255,255,255,255));

		if (mServersStage == SERVERSSTAGE_SERVERS) {
			mRenderer->FillRect(155-62,5,125,25,ARGB(100,0,0,0));
			mRenderer->FillRect(325-62,5,125,25,ARGB(175,0,0,0));

			gFont->SetScale(1.0f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("Servers",155,10,JGETEXT_CENTER);
			gFont->SetColor(ARGB(255,175,175,175));
			gFont->DrawShadowedString("Favorites",325,10,JGETEXT_CENTER);

			gFont->SetScale(0.75f);
			gFont->SetColor(ARGB(255,255,255,255));
			if (!mHasReceivedServers) {
				gFont->DrawShadowedString("Retrieving server list...",20,55);
			}
			else if (mServers.size() == 0) {
				gFont->SetColor(ARGB(255,175,175,175));
				gFont->DrawShadowedString("No servers",20,55);
				gFont->SetColor(ARGB(255,255,255,255));
			}
			gFont->DrawShadowedString("[X] Connect     [[]] Add to Favorites",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20-20,JGETEXT_CENTER);
			gFont->DrawShadowedString("[SELECT] Request Servers     [^] Refresh     [O] Return to Online Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);

			mServersListBox->Render();
		}
		else if (mServersStage == SERVERSSTAGE_FAVORITES) {
			mRenderer->FillRect(155-62,5,125,25,ARGB(175,0,0,0));
			mRenderer->FillRect(325-62,5,125,25,ARGB(100,0,0,0));

			gFont->SetScale(1.0f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("Favorites",325,10,JGETEXT_CENTER);
			gFont->SetColor(ARGB(255,175,175,175));
			gFont->DrawShadowedString("Servers",155,10,JGETEXT_CENTER);

			gFont->SetScale(0.75f);
			if (mFavorites.size() == 0) {
				gFont->SetColor(ARGB(255,175,175,175));
				gFont->DrawShadowedString("No favorites",20,55);
				gFont->SetColor(ARGB(255,255,255,255));
			}
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("[X] Connect     [[]] Delete     [^] Refresh     [O] Return to Online Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);

			mFavoritesListBox->Render();
		}

		if (mPingList->size() > 0) {
			if (mIsPinging) {
				mRenderer->FillRect(SCREEN_WIDTH_2-100,SCREEN_HEIGHT-30-27,200,4,ARGB(255,100,100,100));
				mRenderer->FillRect(SCREEN_WIDTH_2-100,SCREEN_HEIGHT-30-27,200*((float)mPingIndex/(float)mPingList->size()),4,ARGB(255,255,255,255));
			}
		}
	}
	else if (mStage == STAGE_FRIENDS) {
#ifdef _3DS
		if (DUAL_SCREEN()) {
			mRenderer->FillRect(0, 35, SCREEN_WIDTH, 195, ARGB(140,0,0,0));
			gFont->SetScale(1.0f);
			gFont->SetColor(ARGB(255,255,200,0));
			gFont->DrawShadowedString((mFriendsStage == FRIENDSSTAGE_FRIENDS) ? "Friends List" : "Online Players", 20, 10);

			ListBox *lb = (mFriendsStage == FRIENDSSTAGE_FRIENDS) ? mFriendsListBox : mPlayersListBox;
			PlayerItem *sel = (PlayerItem*)lb->GetItem();

			gFont->SetScale(0.85f);
			if (mFriendsStage == FRIENDSSTAGE_FRIENDS && !mHasReceivedFriends) {
				gFont->SetColor(ARGB(255,255,255,255));
				gFont->DrawShadowedString("Retrieving friends list...", SCREEN_WIDTH_2, 110, JGETEXT_CENTER);
			}
			else if (mFriendsStage == FRIENDSSTAGE_PLAYERS && !mHasReceivedPlayers) {
				gFont->SetColor(ARGB(255,255,255,255));
				gFont->DrawShadowedString("Retrieving players list...", SCREEN_WIDTH_2, 110, JGETEXT_CENTER);
			}
			else if (sel == NULL) {
				gFont->SetColor(ARGB(255,180,180,180));
				gFont->DrawShadowedString((mFriendsStage == FRIENDSSTAGE_FRIENDS) ? "No friends" : "No players online", SCREEN_WIDTH_2, 110, JGETEXT_CENTER);
			}
			else {
				gFont->SetScale(1.1f);
				gFont->SetColor(ARGB(255,255,255,255));
				gFont->DrawShadowedString(sel->info.name, SCREEN_WIDTH_2, 92, JGETEXT_CENTER);

				gFont->SetScale(0.85f);
				gFont->SetColor(sel->info.online ? ARGB(255,100,220,100) : ARGB(255,175,175,175));
				gFont->DrawShadowedString(sel->info.online ? "Online" : "Offline", SCREEN_WIDTH_2, 126, JGETEXT_CENTER);
			}

			gFont->SetScale(0.7f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("[Touch/A] View Info   [L/R] Tabs   [B] Back", SCREEN_WIDTH_2, SCREEN_HEIGHT_F - 20, JGETEXT_CENTER);
			return;
		}
#endif
		gFont->SetScale(0.75f);
		gFont->DrawShadowedString("< [L]",10,10,JGETEXT_LEFT);
		gFont->DrawShadowedString("[R] >",SCREEN_WIDTH-10,10,JGETEXT_RIGHT);

		mRenderer->FillRect(0,30,SCREEN_WIDTH,5,ARGB(100,0,0,0));
		mRenderer->FillRect(0,35,SCREEN_WIDTH,187,ARGB(100,0,0,0));

		gFont->DrawShadowedString("name",20,35);
		gFont->DrawShadowedString("online status",SCREEN_WIDTH-30,35,JGETEXT_RIGHT);
		mRenderer->DrawLine(0,50,SCREEN_WIDTH,50,ARGB(255,255,255,255));

		if (mFriendsStage == FRIENDSSTAGE_FRIENDS) {
			mRenderer->FillRect(155-62,5,125,25,ARGB(100,0,0,0));
			mRenderer->FillRect(325-62,5,125,25,ARGB(175,0,0,0));

			gFont->SetScale(1.0f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("Friends",155,10,JGETEXT_CENTER);
			gFont->SetColor(ARGB(255,175,175,175));
			gFont->DrawShadowedString("Players",325,10,JGETEXT_CENTER);

			gFont->SetScale(0.75f);
			gFont->SetColor(ARGB(255,255,255,255));
			if (!mHasReceivedFriends) {
				gFont->DrawShadowedString("Retrieving friends list...",20,55);
			}
			else if (mFriendsListBox->IsEmpty()) {
				gFont->SetColor(ARGB(255,175,175,175));
				gFont->DrawShadowedString("No friends",20,55);
				gFont->SetColor(ARGB(255,255,255,255));
			}
			else {
				mFriendsListBox->Render();
			}

			gFont->DrawShadowedString("[X] View Info     [[]] Delete",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20-20,JGETEXT_CENTER);
			gFont->DrawShadowedString("[SELECT] Request Friends     [O] Return to Online Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);
		}
		else if (mFriendsStage == FRIENDSSTAGE_PLAYERS) {
			mRenderer->FillRect(155-62,5,125,25,ARGB(175,0,0,0));
			mRenderer->FillRect(325-62,5,125,25,ARGB(100,0,0,0));

			gFont->SetScale(1.0f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("Players",325,10,JGETEXT_CENTER);
			gFont->SetColor(ARGB(255,175,175,175));
			gFont->DrawShadowedString("Friends",155,10,JGETEXT_CENTER);

			gFont->SetScale(0.75f);
			gFont->SetColor(ARGB(255,255,255,255));
			if (!mHasReceivedPlayers) {
				gFont->DrawShadowedString("Retrieving players list...",20,55);
			}
			else if (mPlayersListBox->IsEmpty()) {
				gFont->SetColor(ARGB(255,175,175,175));
				gFont->DrawShadowedString("No players online",20,55);
				gFont->SetColor(ARGB(255,255,255,255));
			}
			else {
				mPlayersListBox->Render();
			}

			gFont->DrawShadowedString("[X] View Info     [[]] Add to Friends",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20-20,JGETEXT_CENTER);
			gFont->DrawShadowedString("[SELECT] Request Players     [O] Return to Online Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);
		}
	}
	else if (mStage == STAGE_HELP) {
		mRenderer->FillRect(0,35,SCREEN_WIDTH,205,ARGB(100,0,0,0));

		gFont->DrawShadowedString("[O] Return to Online Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);

		gFont->SetScale(1.0f);
		//gFont->SetColor(ARGB(255,255,255,0));
		gFont->DrawShadowedString("Help",20,10);

		gFont->SetScale(0.75f);
		mHelpTextBox->Render();
	}
	else if (mStage == STAGE_PLAYERINFO) {
		mRenderer->FillRect(0,35,260,205,ARGB(100,0,0,0));
		mRenderer->FillRect(260,35,220,205,ARGB(175,0,0,0));
		gFont->DrawShadowedString("[O] Return to Friends", SCREEN_WIDTH_2, SCREEN_HEIGHT-20, JGETEXT_CENTER);
		gFont->SetScale(1.0f);

		if (mCurrentPlayerInfo != NULL) {
			gFont->DrawShadowedString(mCurrentPlayerInfo->name,35,10);

			if (mHasReceivedInfo) {
				mRenderer->RenderQuad(mPlayerInfoIconQuad,15,13);
				mRenderer->DrawLine(125,35,125,35+205,ARGB(255,255,255,255));

				gFont->SetScale(0.75f);

				gFont->DrawShadowedString("Join Date",115,40,JGETEXT_RIGHT);
				gFont->DrawShadowedString("Last Login Date",115,55,JGETEXT_RIGHT);
				gFont->DrawShadowedString("Kills",115,85,JGETEXT_RIGHT);
				gFont->DrawShadowedString("Deaths",115,100,JGETEXT_RIGHT);
				gFont->DrawShadowedString("Ratio",115,115,JGETEXT_RIGHT);
				gFont->DrawShadowedString("Online Status",115,145,JGETEXT_RIGHT);
				gFont->DrawShadowedString("Current Server",115,160,JGETEXT_RIGHT);

				char buffer[128];

				gFont->DrawShadowedString(mPlayerInfoJoinDate,135,40);
				gFont->DrawShadowedString(mPlayerInfoLoginDate,135,55);

				if (mPlayerInfoKills != -1 || mPlayerInfoKills != -1) {
					sprintf(buffer,"%d",mPlayerInfoKills);
					gFont->DrawShadowedString(buffer,135,85);
					sprintf(buffer,"%d",mPlayerInfoDeaths);
					gFont->DrawShadowedString(buffer,135,100);

					float ratio = 1.0f;
					if (mPlayerInfoDeaths != 0) {
						ratio = (float)mPlayerInfoKills/mPlayerInfoDeaths;
					}
					sprintf(buffer,"%.2f",ratio);
					gFont->DrawShadowedString(buffer,135,115);
				}
				else {
					gFont->SetColor(ARGB(255,175,175,175));
					gFont->DrawShadowedString("-",135,85);
					gFont->DrawShadowedString("-",135,100);
					gFont->DrawShadowedString("-",135,115);
					gFont->SetColor(ARGB(255,255,255,255));
				}

				if (mCurrentPlayerInfo->online) {
					strcpy(buffer,"Online");
				}
				else {
					gFont->SetColor(ARGB(255,175,175,175));
					strcpy(buffer,"Offline");
				}
				gFont->DrawShadowedString(buffer,135,145);
				
				gFont->SetColor(ARGB(255,255,255,255));
				//gFont->SetScale(0.5f);

				if (mPlayerInfoServerPort != -1) {
					//sprintf(buffer,"%s:%d",mCurrentPlayerInfo->serverIp,mCurrentPlayerInfo->serverPort);
					FormatText(buffer,mPlayerInfoServerName,120,0.75f);
					gFont->DrawShadowedString(buffer,135,160);
					FormatText(buffer,mPlayerInfoServerMap,120,0.75f);
					gFont->DrawShadowedString(buffer,135,175);
					gFont->DrawShadowedString("([X] to Connect)",135,190);
				}
				else {
					gFont->SetColor(ARGB(255,175,175,175));
					gFont->DrawShadowedString("None",135,160);
					gFont->SetColor(ARGB(255,255,255,255));
				}

				gFont->DrawShadowedString("Info",275,40);
				mRenderer->DrawLine(260,54,SCREEN_WIDTH,54,ARGB(255,255,255,255));
				mPlayerInfoTextBox->Render();
			}
			else {
				gFont->DrawShadowedString("Retrieving info...",SCREEN_WIDTH_2,SCREEN_HEIGHT_2,JGETEXT_CENTER);
			}
		}
	}
}

#ifdef _3DS
#ifdef _WIIU
#define LOB_MENU_X		8.0f
#define LOB_MENU_W		196.0f
#define LOB_INFO_X		212.0f
#define LOB_INFO_W		(TOUCH_W - LOB_INFO_X - 8.0f)
#define LOB_PAD_X		48.0f
#define LOB_PAD_W		(TOUCH_W - 96.0f)
#define LOB_PAD_COL_W	((LOB_PAD_W - 8.0f) * 0.5f)
#define LOB_PAD_COL_X1	(LOB_PAD_X + LOB_PAD_COL_W + 8.0f)
#else
#define LOB_MENU_X		8.0f
#define LOB_MENU_W		(TOUCH_W - 16.0f)
#define LOB_PAD_X		8.0f
#define LOB_PAD_W		(TOUCH_W - 16.0f)
#define LOB_PAD_COL_W	(TOUCH_COL_W - 4.0f)
#define LOB_PAD_COL_X1	(4.0f + TOUCH_COL_STEP)
#endif
#define LOB_MENU_H		36.0f
#define LOB_MENU_STEP	40.0f
#define LOB_MENU_Y0		(TOUCH_HEADER_H + 6.0f)

#define LOB_TAB_Y		(TOUCH_HEADER_H + 3.0f)
#define LOB_TAB_H		22.0f
#define LOB_LIST_X		4.0f
#define LOB_LIST_Y		(LOB_TAB_Y + LOB_TAB_H + 4.0f)
#define LOB_SCROLL_W	28.0f
#define LOB_LIST_W		(TOUCH_W - 12.0f - LOB_SCROLL_W)
#define LOB_SCROLL_X	(TOUCH_W - 4.0f - LOB_SCROLL_W)
#define LOB_ROW_H		28.0f
#define LOB_VISIBLE		5
#define LOB_LIST_H		(LOB_ROW_H * LOB_VISIBLE)
#define LOB_ACT_Y		(LOB_LIST_Y + LOB_LIST_H + 5.0f)
#define LOB_ACT_H		(TOUCH_H - LOB_ACT_Y - 4.0f)

#define LOB_HIT_ACT0	-200
#define LOB_HIT_ACT1	-201
#define LOB_HIT_ACT2	-202
#define LOB_HIT_ACT3	-203
#define LOB_HIT_PGUP	-210
#define LOB_HIT_PGDN	-211
#define LOB_HIT_JOIN	-212

void GameStateLobby::ConnectSelectedServer()
{
	ListBox *lb = (mServersStage == SERVERSSTAGE_SERVERS) ? mServersListBox : mFavoritesListBox;
	ServerItem *item = (ServerItem*)lb->GetItem();
	if (item == NULL) return;
	char decoding[2000];
	if (strcmp(gName, DecodeText(decoding, gEncodedName)) != 0 || strcmp(gDisplayName, DecodeText(decoding, gEncodedDisplayName)) != 0) {
		mParent->SetNextState(GAME_STATE_MENU);
		return;
	}
	strcpy(decoding, "");
	gServerName = item->info.name;
	gServerIP = item->info.ip;
	gServerPort = item->info.port;
	mParent->SetNextState(GAME_STATE_ONLINE);
}

void GameStateLobby::RequestServerList()
{
	mServers.clear();
	mServersListBox->Clear();
	mHasReceivedServers = false;
	mIsPinging = false;
	char decoding[2000];
	char request[2000];
	sprintf(request, DecodeText(decoding, "148215202214219201215215148208206215217215202214219201215215147204217209209"));
	strcpy(decoding, "");
	gHttpManager->SendRequest(request);
}

void GameStateLobby::ToggleFavoriteSelected()
{
	if (mServersStage == SERVERSSTAGE_SERVERS) {
		ServerItem *item = (ServerItem*)mServersListBox->GetItem();
		if (item == NULL) return;
		bool exists = false;
		for (int i = 0; i < (int)mFavorites.size(); i++) {
			if (strcmp(item->info.ip, mFavorites[i].ip) == 0 && item->info.port == mFavorites[i].port) {
				exists = true;
			}
		}
		if (!exists) {
			mFavorites.push_back(item->info);
			mFavorites.back().id = mFavoritesCounter++;
			mFavoritesListBox->AddItem(new ServerItem(item->info));
			FILE* file = fopen("data/favorites.txt", "a+");
			if (file != NULL) {
				fseek(file, -3, SEEK_END);
				int c1 = fgetc(file);
				int c2 = fgetc(file);
				if (c1 != '\r' || c2 != '\n') {
					fputs("\r\n", file);
				}
				fseek(file, 0, SEEK_END);
				fprintf(file, "%s:%i\r\n", item->info.ip, item->info.port);
				fclose(file);
			}
		}
	}
	else if (mServersStage == SERVERSSTAGE_FAVORITES) {
		ServerItem *item = (ServerItem*)mFavoritesListBox->GetItem();
		if (item == NULL) return;
		for (int i = 0; i < (int)mFavorites.size(); i++) {
			if (strcmp(item->info.ip, mFavorites[i].ip) == 0 && item->info.port == mFavorites[i].port) {
				mFavorites.erase(mFavorites.begin() + i);
				break;
			}
		}
		mFavoritesListBox->RemoveItem(item);
		FILE* file = fopen("data/favorites.txt", "w");
		if (file != NULL) {
			for (int i = 0; i < (int)mFavorites.size(); i++) {
				fprintf(file, "%s:%i\r\n", mFavorites[i].ip, mFavorites[i].port);
			}
			fclose(file);
		}
	}
}

void GameStateLobby::RequestFriendsOrPlayers()
{
	char decoding[2000];
	char request[2000];
	if (mFriendsStage == FRIENDSSTAGE_FRIENDS) {
		mFriendsListBox->Clear();
		mHasReceivedFriends = false;
		sprintf(request, DecodeText(decoding, "148197200199212217211216216147209205216216203214206201211200216146205216210208164207202221162137216"), gKey);
	}
	else {
		mPlayersListBox->Clear();
		mHasReceivedPlayers = false;
		sprintf(request, DecodeText(decoding, "148197200199212217211216216147209205216216213208198221202214216146205216210208"));
	}
	strcpy(decoding, "");
	gHttpManager->SendRequest(request);
}

void GameStateLobby::ToggleFriendSelected()
{
	if (mFriendsStage == FRIENDSSTAGE_FRIENDS) {
		PlayerItem *item = (PlayerItem*)mFriendsListBox->GetItem();
		if (item == NULL) return;
		char decoding[2000];
		char data[2000];
		sprintf(data, DecodeText(decoding, "208201222161138215139202215205202210201207202221162137216138216201216215206211211161138215"), gKey, item->info.key, gSessionKey);
		strcpy(decoding, "");
		gHttpManager->SendRequest("/accounts/deletefriend.html", data, REQUEST_POST);
		if (mCurrentPlayerInfo == &item->info) mCurrentPlayerInfo = NULL;
		mFriendsListBox->RemoveItem(item);
	}
	else {
		PlayerItem *item = (PlayerItem*)mPlayersListBox->GetItem();
		if (item == NULL) return;
		char *key = item->info.key;
		bool exists = false;
		for (int i = 0; i < (int)mFriendsListBox->mItems.size(); i++) {
			char *key2 = ((PlayerItem*)mFriendsListBox->mItems[i])->info.key;
			if (strcmp(key, key2) == 0) {
				exists = true;
				break;
			}
		}
		if (!exists) {
			mFriendsListBox->AddItem(new PlayerItem(item->info));
			mFriendsListBox->Sort(PlayerItem::Compare);
			char decoding[2000];
			char data[2000];
			sprintf(data, DecodeText(decoding, "208201222161138215139202215205202210201207202221162137216138216201216215206211211161138215"), gKey, item->info.key, gSessionKey);
			strcpy(decoding, "");
			gHttpManager->SendRequest("/accounts/addfriend.html", data, REQUEST_POST);
		}
	}
}

void GameStateLobby::OpenSelectedPlayerInfo()
{
	ListBox *lb = (mFriendsStage == FRIENDSSTAGE_FRIENDS) ? mFriendsListBox : mPlayersListBox;
	PlayerItem *item = (PlayerItem*)lb->GetItem();
	if (item == NULL) return;
	mCurrentPlayerInfo = &item->info;
	mHasReceivedInfo = false;
	char decoding[2000];
	char request[2000];
	sprintf(request, DecodeText(decoding, "148197200199212217211216216147204201217205211202212146205216210208164207202221162137216"), mCurrentPlayerInfo->key);
	strcpy(decoding, "");
	gHttpManager->SendRequest(request);
	mStage = STAGE_PLAYERINFO;
}

void GameStateLobby::JoinPlayerInfoServer()
{
	if (!mHasReceivedInfo || mPlayerInfoServerPort == -1) return;
	char decoding[2000];
	if (strcmp(gName, DecodeText(decoding, gEncodedName)) != 0 || strcmp(gDisplayName, DecodeText(decoding, gEncodedDisplayName)) != 0) {
		mParent->SetNextState(GAME_STATE_MENU);
		return;
	}
	strcpy(decoding, "");
	gServerName = "";
	gServerIP = mPlayerInfoServerIp;
	gServerPort = mPlayerInfoServerPort;
	mParent->SetNextState(GAME_STATE_ONLINE);
}

int GameStateLobby::HitTest(int px, int py)
{
	if (mStage == STAGE_MENU) {
		for (int i = 0; i < 5; i++) {
			float y = LOB_MENU_Y0 + i * LOB_MENU_STEP;
			if (TouchInRect(px, py, LOB_MENU_X, y, LOB_MENU_W, LOB_MENU_H)) return i;
		}
		return TOUCH_HIT_NONE;
	}

	int hdr = TouchHeaderHitTestEx(px, py, true, false);
	if (hdr != TOUCH_HIT_NONE) return hdr;

	if (mStage == STAGE_SERVERS || mStage == STAGE_FRIENDS) {
		int tab = TouchTabsHitTest(px, py, LOB_TAB_Y, LOB_TAB_H);
		if (tab != TOUCH_HIT_NONE) return tab;

		int sb = TouchScrollbarHitTest(px, py, LOB_SCROLL_X, LOB_LIST_Y, LOB_SCROLL_W, LOB_LIST_H);
		if (sb != TOUCH_HIT_NONE) return sb;

		ListBox *lb = NULL;
		int numBtns = 3;
		if (mStage == STAGE_SERVERS) {
			lb = (mServersStage == SERVERSSTAGE_SERVERS) ? mServersListBox : mFavoritesListBox;
			numBtns = (mServersStage == SERVERSSTAGE_SERVERS) ? 4 : 3;
		}
		else {
			lb = (mFriendsStage == FRIENDSSTAGE_FRIENDS) ? mFriendsListBox : mPlayersListBox;
			numBtns = 3;
		}

		float bw = (TOUCH_W - 8.0f - (numBtns - 1) * 4.0f) / (float)numBtns;
		for (int b = 0; b < numBtns; b++) {
			float bx = 4.0f + b * (bw + 4.0f);
			if (TouchInRect(px, py, bx, LOB_ACT_Y, bw, LOB_ACT_H)) return LOB_HIT_ACT0 - b;
		}

		if (lb != NULL && TouchInRect(px, py, LOB_LIST_X, LOB_LIST_Y, LOB_LIST_W, LOB_LIST_H)) {
			int row = (int)((py - LOB_LIST_Y) / LOB_ROW_H);
			if (row >= 0 && row < LOB_VISIBLE) {
				int idx = lb->mScrollIndex + row;
				if (idx >= 0 && idx < (int)lb->mItems.size()) return idx;
			}
		}
		return TOUCH_HIT_NONE;
	}

	if (mStage == STAGE_NEWS || mStage == STAGE_HELP) {
		if (TouchInRect(px, py, LOB_PAD_X, 44.0f, LOB_PAD_COL_W, 44.0f)) return LOB_HIT_PGUP;
		if (TouchInRect(px, py, LOB_PAD_COL_X1, 44.0f, LOB_PAD_COL_W, 44.0f)) return TOUCH_HIT_SCROLL_UP;
		if (TouchInRect(px, py, LOB_PAD_X, 96.0f, LOB_PAD_COL_W, 44.0f)) return LOB_HIT_PGDN;
		if (TouchInRect(px, py, LOB_PAD_COL_X1, 96.0f, LOB_PAD_COL_W, 44.0f)) return TOUCH_HIT_SCROLL_DN;
		if (TouchInRect(px, py, LOB_PAD_X, TOUCH_H - 48.0f, LOB_PAD_W, 40.0f)) return TOUCH_HIT_BACK;
		return TOUCH_HIT_NONE;
	}

	if (mStage == STAGE_PLAYERINFO) {
		if (mHasReceivedInfo && mPlayerInfoServerPort != -1) {
			if (TouchInRect(px, py, LOB_PAD_X, 44.0f, LOB_PAD_W, 44.0f)) return LOB_HIT_JOIN;
		}
		if (TouchInRect(px, py, LOB_PAD_X, 100.0f, LOB_PAD_COL_W, 42.0f)) return TOUCH_HIT_SCROLL_UP;
		if (TouchInRect(px, py, LOB_PAD_COL_X1, 100.0f, LOB_PAD_COL_W, 42.0f)) return TOUCH_HIT_SCROLL_DN;
		if (TouchInRect(px, py, LOB_PAD_X, TOUCH_H - 48.0f, LOB_PAD_W, 40.0f)) return TOUCH_HIT_BACK;
		return TOUCH_HIT_NONE;
	}

	return TOUCH_HIT_NONE;
}

void GameStateLobby::UpdateTouch()
{
	int x, y;
	ListBox *activeList = NULL;
	if (mStage == STAGE_SERVERS) {
		activeList = (mServersStage == SERVERSSTAGE_SERVERS) ? mServersListBox : mFavoritesListBox;
	}
	else if (mStage == STAGE_FRIENDS) {
		activeList = (mFriendsStage == FRIENDSSTAGE_FRIENDS) ? mFriendsListBox : mPlayersListBox;
	}

	if (activeList != NULL) {
		int n = (int)activeList->mItems.size();
		int maxScroll = n - LOB_VISIBLE;
		if (maxScroll < 0) maxScroll = 0;
		if (activeList->mScrollIndex > maxScroll) activeList->mScrollIndex = maxScroll;
		if (activeList->mScrollIndex < 0) activeList->mScrollIndex = 0;
	}

	if (JGEGetTouchDown(&x, &y)) {
		mTouchHit = HitTest(x, y);
		mTouchDownY = y;
		mTouchDragging = false;
		mTouchWasSelected = false;
		if (mStage == STAGE_MENU && mTouchHit >= 0 && mTouchHit < 5) {
			if (mGuiController->GetCurr() != mTouchHit) {
				mGuiController->SetCurr(mTouchHit);
				mInfoX = -400.0f;
			}
		}
		else if (activeList != NULL && mTouchHit >= 0) {
			mTouchDragStartScroll = activeList->mScrollIndex;
			mTouchWasSelected = (mTouchHit == activeList->mItemIndex);
		}
	}
	else if (JGEGetTouch(&x, &y)) {
		if (activeList != NULL && mTouchHit >= 0 && (int)activeList->mItems.size() > LOB_VISIBLE) {
			int dy = y - mTouchDownY;
			if (abs(dy) >= 10) mTouchDragging = true;
			if (mTouchDragging) {
				int maxScroll = (int)activeList->mItems.size() - LOB_VISIBLE;
				int newScroll = mTouchDragStartScroll + (int)(-(float)dy / LOB_ROW_H);
				if (newScroll < 0) newScroll = 0;
				if (newScroll > maxScroll) newScroll = maxScroll;
				activeList->mScrollIndex = newScroll;
			}
		}
	}
	else if (JGEGetTouchUp(&x, &y)) {
		int pressed = mTouchHit;
		bool wasDrag = mTouchDragging;
		mTouchHit = TOUCH_HIT_NONE;
		mTouchDragging = false;
		if (wasDrag) return;

		int hit = HitTest(x, y);
		if (hit != pressed || hit == TOUCH_HIT_NONE) return;

		if (mStage == STAGE_MENU) {
			static const int ids[5] = { STAGE_SERVERS, STAGE_FRIENDS, STAGE_NEWS, STAGE_HELP, -1 };
			if (hit >= 0 && hit < 5) {
				ButtonPressed(100, ids[hit]);
			}
			return;
		}

		if (hit == TOUCH_HIT_BACK) {
			if (mStage == STAGE_PLAYERINFO) mStage = STAGE_FRIENDS;
			else mStage = STAGE_MENU;
			return;
		}

		if (mStage == STAGE_SERVERS) {
			if (hit == TOUCH_HIT_TAB0) { mServersStage = SERVERSSTAGE_SERVERS; return; }
			if (hit == TOUCH_HIT_TAB1) { mServersStage = SERVERSSTAGE_FAVORITES; return; }
			int maxScroll = (int)activeList->mItems.size() - LOB_VISIBLE;
			if (maxScroll < 0) maxScroll = 0;
			if (hit == TOUCH_HIT_SCROLL_UP) {
				activeList->mScrollIndex -= LOB_VISIBLE;
				if (activeList->mScrollIndex < 0) activeList->mScrollIndex = 0;
			}
			else if (hit == TOUCH_HIT_SCROLL_DN) {
				activeList->mScrollIndex += LOB_VISIBLE;
				if (activeList->mScrollIndex > maxScroll) activeList->mScrollIndex = maxScroll;
			}
			else if (hit == LOB_HIT_ACT0) {
				ConnectSelectedServer();
			}
			else if (hit == LOB_HIT_ACT1) {
				ToggleFavoriteSelected();
			}
			else if (hit == LOB_HIT_ACT2) {
				PingServers(mServersStage);
			}
			else if (hit == LOB_HIT_ACT3 && mServersStage == SERVERSSTAGE_SERVERS) {
				RequestServerList();
			}
			else if (hit >= 0 && hit < (int)activeList->mItems.size()) {
				if (mTouchWasSelected && hit == activeList->mItemIndex) {
					ConnectSelectedServer();
				}
				else {
					activeList->mItemIndex = hit;
				}
			}
		}
		else if (mStage == STAGE_FRIENDS) {
			if (hit == TOUCH_HIT_TAB0) { mFriendsStage = FRIENDSSTAGE_FRIENDS; return; }
			if (hit == TOUCH_HIT_TAB1) { mFriendsStage = FRIENDSSTAGE_PLAYERS; return; }
			int maxScroll = (int)activeList->mItems.size() - LOB_VISIBLE;
			if (maxScroll < 0) maxScroll = 0;
			if (hit == TOUCH_HIT_SCROLL_UP) {
				activeList->mScrollIndex -= LOB_VISIBLE;
				if (activeList->mScrollIndex < 0) activeList->mScrollIndex = 0;
			}
			else if (hit == TOUCH_HIT_SCROLL_DN) {
				activeList->mScrollIndex += LOB_VISIBLE;
				if (activeList->mScrollIndex > maxScroll) activeList->mScrollIndex = maxScroll;
			}
			else if (hit == LOB_HIT_ACT0) {
				OpenSelectedPlayerInfo();
			}
			else if (hit == LOB_HIT_ACT1) {
				ToggleFriendSelected();
			}
			else if (hit == LOB_HIT_ACT2) {
				RequestFriendsOrPlayers();
			}
			else if (hit >= 0 && hit < (int)activeList->mItems.size()) {
				if (mTouchWasSelected && hit == activeList->mItemIndex) {
					OpenSelectedPlayerInfo();
				}
				else {
					activeList->mItemIndex = hit;
				}
			}
		}
		else if (mStage == STAGE_NEWS || mStage == STAGE_HELP) {
			ListBox *tb = (mStage == STAGE_NEWS) ? mNewsTextBox : mHelpTextBox;
			int maxScroll = (int)tb->mItems.size() - tb->mItemsPerPage;
			if (maxScroll < 0) maxScroll = 0;
			int delta = 0;
			if (hit == LOB_HIT_PGUP) delta = -tb->mItemsPerPage;
			else if (hit == TOUCH_HIT_SCROLL_UP) delta = -3;
			else if (hit == TOUCH_HIT_SCROLL_DN) delta = 3;
			else if (hit == LOB_HIT_PGDN) delta = tb->mItemsPerPage;
			if (delta != 0) {
				int idx = tb->mItemIndex + delta;
				if (idx < 0) idx = 0;
				if (idx > maxScroll) idx = maxScroll;
				tb->mItemIndex = idx;
				tb->mScrollIndex = idx;
			}
		}
		else if (mStage == STAGE_PLAYERINFO) {
			if (hit == LOB_HIT_JOIN) {
				JoinPlayerInfoServer();
			}
			else if (hit == TOUCH_HIT_SCROLL_UP || hit == TOUCH_HIT_SCROLL_DN) {
				int maxScroll = (int)mPlayerInfoTextBox->mItems.size() - mPlayerInfoTextBox->mItemsPerPage;
				if (maxScroll < 0) maxScroll = 0;
				int idx = mPlayerInfoTextBox->mItemIndex + ((hit == TOUCH_HIT_SCROLL_UP) ? -3 : 3);
				if (idx < 0) idx = 0;
				if (idx > maxScroll) idx = maxScroll;
				mPlayerInfoTextBox->mItemIndex = idx;
				mPlayerInfoTextBox->mScrollIndex = idx;
			}
		}
	}
}
#endif

void GameStateLobby::RenderBottom()
{
#ifdef _3DS
	if (DUAL_SCREEN()) {
		int tx, ty;
		bool touching = JGEGetTouch(&tx, &ty);
		int hover = (touching && !mTouchDragging && mTouchHit != TOUCH_HIT_NONE && HitTest(tx, ty) == mTouchHit) ? mTouchHit : TOUCH_HIT_NONE;

		if (mStage == STAGE_MENU) {
			DrawTouchHeaderEx("Online Lobby", false, false, hover, gDisplayName, ARGB(255,255,200,0));
			static const char* labels[5] = { "Servers", "Friends", "News", "Help", "Logout" };
			int curr = mGuiController->GetCurr();
			for (int i = 0; i < 5; i++) {
				float y = LOB_MENU_Y0 + i * LOB_MENU_STEP;
				DrawTouchButtonText(LOB_MENU_X, y, LOB_MENU_W, LOB_MENU_H, labels[i], 0.95f, i == curr, hover == i);
			}
#ifdef _WIIU
			// Widescreen GamePad right panel: player profile + selected option info.
			float py = LOB_MENU_Y0;
			float ph = 4 * LOB_MENU_STEP + LOB_MENU_H;
			DrawTouchPanel(LOB_INFO_X, py, LOB_INFO_W, ph);

			if (gIconQuad != NULL) {
				mRenderer->RenderQuad(gIconQuad, LOB_INFO_X + 12.0f, py + 12.0f, 0.0f, 2.0f, 2.0f);
			}
			gFont->SetBase(0);
			gFont->SetScale(0.85f);
			gFont->SetColor(ARGB(255,255,200,80));
			gFont->DrawShadowedString(gDisplayName, LOB_INFO_X + 38.0f, py + 14.0f);
			mRenderer->DrawLine(LOB_INFO_X + 10.0f, py + 38.0f, LOB_INFO_X + LOB_INFO_W - 10.0f, py + 38.0f, ARGB(255,100,110,110));

			char statBuf[64];
			gFont->SetScale(0.72f);
			gFont->SetColor(ARGB(255,190,195,195));
			gFont->DrawShadowedString("Kills", LOB_INFO_X + 14.0f, py + 48.0f);
			gFont->DrawShadowedString("Deaths", LOB_INFO_X + 14.0f, py + 66.0f);
			gFont->DrawShadowedString("K/D Ratio", LOB_INFO_X + 14.0f, py + 84.0f);

			gFont->SetColor(ARGB(255,255,255,255));
			if (gKills != -1 || gDeaths != -1) {
				sprintf(statBuf, "%d", gKills);
				gFont->DrawShadowedString(statBuf, LOB_INFO_X + LOB_INFO_W - 14.0f, py + 48.0f, JGETEXT_RIGHT);
				sprintf(statBuf, "%d", gDeaths);
				gFont->DrawShadowedString(statBuf, LOB_INFO_X + LOB_INFO_W - 14.0f, py + 66.0f, JGETEXT_RIGHT);
				float ratio = (gDeaths != 0) ? ((float)gKills / gDeaths) : 1.0f;
				sprintf(statBuf, "%.2f", ratio);
				gFont->DrawShadowedString(statBuf, LOB_INFO_X + LOB_INFO_W - 14.0f, py + 84.0f, JGETEXT_RIGHT);
			}
			else {
				gFont->DrawShadowedString("-", LOB_INFO_X + LOB_INFO_W - 14.0f, py + 48.0f, JGETEXT_RIGHT);
				gFont->DrawShadowedString("-", LOB_INFO_X + LOB_INFO_W - 14.0f, py + 66.0f, JGETEXT_RIGHT);
				gFont->DrawShadowedString("-", LOB_INFO_X + LOB_INFO_W - 14.0f, py + 84.0f, JGETEXT_RIGHT);
			}

			mRenderer->DrawLine(LOB_INFO_X + 10.0f, py + 110.0f, LOB_INFO_X + LOB_INFO_W - 10.0f, py + 110.0f, ARGB(255,100,110,110));
			static const char* ldescs[5] = {
				"Browse & join servers",
				"Friends & online players",
				"Latest CSPSP news",
				"Online guide & FAQ",
				"Return to main menu"
			};
			if (curr >= 0 && curr < 5) {
				gFont->SetScale(0.8f);
				gFont->SetColor(ARGB(255,255,200,80));
				gFont->DrawShadowedString(labels[curr], LOB_INFO_X + LOB_INFO_W * 0.5f, py + 124.0f, JGETEXT_CENTER);
				gFont->SetScale(0.68f);
				gFont->SetColor(ARGB(255,230,230,230));
				gFont->DrawShadowedString(ldescs[curr], LOB_INFO_X + LOB_INFO_W * 0.5f, py + 148.0f, JGETEXT_CENTER);
			}
#endif
		}
		else if (mStage == STAGE_SERVERS) {
			ListBox *lb = (mServersStage == SERVERSSTAGE_SERVERS) ? mServersListBox : mFavoritesListBox;
			int n = (int)lb->mItems.size();
			int maxScroll = n - LOB_VISIBLE;
			if (maxScroll < 0) maxScroll = 0;
			if (lb->mScrollIndex > maxScroll) lb->mScrollIndex = maxScroll;
			if (lb->mScrollIndex < 0) lb->mScrollIndex = 0;

			char cnt[24];
			sprintf(cnt, "%d", n);
			DrawTouchHeaderEx("Servers", true, false, hover, cnt, ARGB(255,200,200,200));
			DrawTouchTabs(LOB_TAB_Y, LOB_TAB_H, "Servers", "Favorites", mServersStage, hover);

			DrawTouchPanel(LOB_LIST_X, LOB_LIST_Y, LOB_LIST_W, LOB_LIST_H);
			if (n == 0) {
				gFont->SetBase(0);
				gFont->SetScale(0.75f);
				gFont->SetColor(ARGB(255,180,180,180));
				const char* msg = (mServersStage == SERVERSSTAGE_SERVERS)
					? (mHasReceivedServers ? "No servers" : "Loading servers...")
					: "No favorites";
				gFont->DrawShadowedString(msg, LOB_LIST_X + LOB_LIST_W * 0.5f, LOB_LIST_Y + LOB_LIST_H * 0.5f - 6.0f, JGETEXT_CENTER);
			}
			else {
				for (int i = 0; i < LOB_VISIBLE; i++) {
					int idx = lb->mScrollIndex + i;
					if (idx >= n) break;
					ServerItem *item = (ServerItem*)lb->mItems[idx];
					float ry = LOB_LIST_Y + i * LOB_ROW_H;
					bool sel = (idx == lb->mItemIndex);
					DrawTouchButton(LOB_LIST_X + 2.0f, ry + 1.0f, LOB_LIST_W - 4.0f, LOB_ROW_H - 2.0f, sel, hover == idx);

					gFont->SetBase(0);
					gFont->SetScale(0.68f);
					gFont->SetColor(ARGB(255,255,255,255));
					char nameBuf[128];
#ifdef _WIIU
					FormatText(nameBuf, item->info.name, LOB_LIST_W - 190.0f, 0.68f);
					gFont->DrawShadowedString(nameBuf, LOB_LIST_X + 8.0f, ry + (LOB_ROW_H - gFont->GetHeight()) * 0.5f);

					char mapBuf[64];
					FormatText(mapBuf, item->info.map, 92.0f, 0.62f);
					gFont->SetScale(0.62f);
					gFont->SetColor(ARGB(255,200,220,255));
					gFont->DrawShadowedString(mapBuf, LOB_LIST_X + LOB_LIST_W - 174.0f, ry + (LOB_ROW_H - gFont->GetHeight()) * 0.5f);
#else
					FormatText(nameBuf, item->info.name, LOB_LIST_W - 80.0f, 0.68f);
					gFont->DrawShadowedString(nameBuf, LOB_LIST_X + 8.0f, ry + (LOB_ROW_H - gFont->GetHeight()) * 0.5f);
#endif

					char meta[32];
					if (item->info.ping == MAXPING) sprintf(meta, "%i/%i  ???", item->info.numPlayers, item->info.numMaxPlayers);
					else sprintf(meta, "%i/%i %ims", item->info.numPlayers, item->info.numMaxPlayers, item->info.ping);
					gFont->SetScale(0.6f);
					gFont->SetColor(ARGB(255,220,220,220));
					gFont->DrawShadowedString(meta, LOB_LIST_X + LOB_LIST_W - 6.0f, ry + (LOB_ROW_H - gFont->GetHeight()) * 0.5f, JGETEXT_RIGHT);
				}
			}
			DrawTouchScrollbar(LOB_SCROLL_X, LOB_LIST_Y, LOB_SCROLL_W, LOB_LIST_H, lb->mScrollIndex, LOB_VISIBLE, n, hover);

			int numBtns = (mServersStage == SERVERSSTAGE_SERVERS) ? 4 : 3;
			const char* labelsS[4] = { "Connect", "+Fav", "Ping", "List" };
			const char* labelsF[3] = { "Connect", "Delete", "Ping" };
			const char** labels = (mServersStage == SERVERSSTAGE_SERVERS) ? labelsS : labelsF;
			float bw = (TOUCH_W - 8.0f - (numBtns - 1) * 4.0f) / (float)numBtns;
			for (int b = 0; b < numBtns; b++) {
				float bx = 4.0f + b * (bw + 4.0f);
				DrawTouchButtonText(bx, LOB_ACT_Y, bw, LOB_ACT_H, labels[b], 0.75f, b == 0 && n > 0, hover == (LOB_HIT_ACT0 - b));
			}
		}
		else if (mStage == STAGE_FRIENDS) {
			ListBox *lb = (mFriendsStage == FRIENDSSTAGE_FRIENDS) ? mFriendsListBox : mPlayersListBox;
			int n = (int)lb->mItems.size();
			int maxScroll = n - LOB_VISIBLE;
			if (maxScroll < 0) maxScroll = 0;
			if (lb->mScrollIndex > maxScroll) lb->mScrollIndex = maxScroll;
			if (lb->mScrollIndex < 0) lb->mScrollIndex = 0;

			char cnt[24];
			sprintf(cnt, "%d", n);
			DrawTouchHeaderEx("Friends", true, false, hover, cnt, ARGB(255,200,200,200));
			DrawTouchTabs(LOB_TAB_Y, LOB_TAB_H, "Friends", "Players", mFriendsStage, hover);

			DrawTouchPanel(LOB_LIST_X, LOB_LIST_Y, LOB_LIST_W, LOB_LIST_H);
			if (n == 0) {
				gFont->SetBase(0);
				gFont->SetScale(0.75f);
				gFont->SetColor(ARGB(255,180,180,180));
				const char* msg = (mFriendsStage == FRIENDSSTAGE_FRIENDS)
					? (mHasReceivedFriends ? "No friends" : "Loading friends...")
					: (mHasReceivedPlayers ? "No players online" : "Loading players...");
				gFont->DrawShadowedString(msg, LOB_LIST_X + LOB_LIST_W * 0.5f, LOB_LIST_Y + LOB_LIST_H * 0.5f - 6.0f, JGETEXT_CENTER);
			}
			else {
				for (int i = 0; i < LOB_VISIBLE; i++) {
					int idx = lb->mScrollIndex + i;
					if (idx >= n) break;
					PlayerItem *item = (PlayerItem*)lb->mItems[idx];
					float ry = LOB_LIST_Y + i * LOB_ROW_H;
					bool sel = (idx == lb->mItemIndex);
					DrawTouchButton(LOB_LIST_X + 2.0f, ry + 1.0f, LOB_LIST_W - 4.0f, LOB_ROW_H - 2.0f, sel, hover == idx);

					gFont->SetBase(0);
					gFont->SetScale(0.75f);
					gFont->SetColor(item->info.online ? ARGB(255,255,255,255) : ARGB(255,180,180,180));
					gFont->DrawShadowedString(item->info.name, LOB_LIST_X + 8.0f, ry + (LOB_ROW_H - gFont->GetHeight()) * 0.5f);

					gFont->SetScale(0.65f);
					gFont->SetColor(item->info.online ? ARGB(255,100,220,100) : ARGB(255,160,160,160));
					gFont->DrawShadowedString(item->info.online ? "Online" : "Offline", LOB_LIST_X + LOB_LIST_W - 8.0f, ry + (LOB_ROW_H - gFont->GetHeight()) * 0.5f, JGETEXT_RIGHT);
				}
			}
			DrawTouchScrollbar(LOB_SCROLL_X, LOB_LIST_Y, LOB_SCROLL_W, LOB_LIST_H, lb->mScrollIndex, LOB_VISIBLE, n, hover);

			const char* labels[3] = {
				"View Info",
				(mFriendsStage == FRIENDSSTAGE_FRIENDS) ? "Delete" : "+Friend",
				"Refresh"
			};
			float bw = (TOUCH_W - 16.0f) / 3.0f;
			for (int b = 0; b < 3; b++) {
				float bx = 4.0f + b * (bw + 4.0f);
				DrawTouchButtonText(bx, LOB_ACT_Y, bw, LOB_ACT_H, labels[b], 0.75f, b == 0 && n > 0, hover == (LOB_HIT_ACT0 - b));
			}
		}
		else if (mStage == STAGE_NEWS || mStage == STAGE_HELP) {
			DrawTouchHeaderEx((mStage == STAGE_NEWS) ? "News" : "Help", true, false, hover, NULL, 0);
			DrawTouchButtonText(LOB_PAD_X, 44.0f, LOB_PAD_COL_W, 44.0f, "Page Up", 0.85f, false, hover == LOB_HIT_PGUP);
			DrawTouchButtonText(LOB_PAD_COL_X1, 44.0f, LOB_PAD_COL_W, 44.0f, "Scroll Up", 0.85f, false, hover == TOUCH_HIT_SCROLL_UP);
			DrawTouchButtonText(LOB_PAD_X, 96.0f, LOB_PAD_COL_W, 44.0f, "Page Down", 0.85f, false, hover == LOB_HIT_PGDN);
			DrawTouchButtonText(LOB_PAD_COL_X1, 96.0f, LOB_PAD_COL_W, 44.0f, "Scroll Down", 0.85f, false, hover == TOUCH_HIT_SCROLL_DN);
			DrawTouchButtonText(LOB_PAD_X, TOUCH_H - 48.0f, LOB_PAD_W, 40.0f, "Return to Lobby", 0.85f, false, hover == TOUCH_HIT_BACK);
		}
		else if (mStage == STAGE_PLAYERINFO) {
			const char* pname = (mCurrentPlayerInfo != NULL) ? mCurrentPlayerInfo->name : "Player Info";
			DrawTouchHeaderEx(pname, true, false, hover, NULL, 0);
			if (mHasReceivedInfo && mPlayerInfoServerPort != -1) {
				DrawTouchButtonText(LOB_PAD_X, 44.0f, LOB_PAD_W, 44.0f, "Join Server", 0.9f, true, hover == LOB_HIT_JOIN);
			}
			else {
				DrawTouchPanel(LOB_PAD_X, 44.0f, LOB_PAD_W, 44.0f);
				gFont->SetBase(0);
				gFont->SetScale(0.75f);
				gFont->SetColor(ARGB(255,180,180,180));
				gFont->DrawShadowedString(mHasReceivedInfo ? "Not in a server" : "Loading profile...", TOUCH_W * 0.5f, 60.0f, JGETEXT_CENTER);
			}
			DrawTouchButtonText(LOB_PAD_X, 100.0f, LOB_PAD_COL_W, 42.0f, "Bio Up", 0.85f, false, hover == TOUCH_HIT_SCROLL_UP);
			DrawTouchButtonText(LOB_PAD_COL_X1, 100.0f, LOB_PAD_COL_W, 42.0f, "Bio Down", 0.85f, false, hover == TOUCH_HIT_SCROLL_DN);
			DrawTouchButtonText(LOB_PAD_X, TOUCH_H - 48.0f, LOB_PAD_W, 40.0f, "Return to Friends", 0.85f, false, hover == TOUCH_HIT_BACK);
		}
		return;
	}
#endif
	RenderBackgroundCover();
}

bool GameStateLobby::LoadLatestNews(char* buffer)
{
	char* s;

	s = strstr(buffer,"LATESTNEWS");
	if (s == NULL) {
		return false;		
	}

	s += strlen("LATESTNEWS") + 2;

	FormatText(mLatestNewsLines,s,225,0.75f);
	
	return true;
}

bool GameStateLobby::LoadNews(char* buffer)
{
	char* s;

	s = strstr(buffer,"NEWS");
	if (s == NULL) {
		return false;		
	}

	s += strlen("NEWS") + 2;

	mNewsTextBox->Clear();
	mNewsTextBox->AddText(s);
	
	return true;
}


bool GameStateLobby::LoadServers(char* buffer)
{
	char* s;

	s = strstr(buffer,"SERVERS");
	if (s == NULL) {
		return false;		
	}

	s += strlen("SERVERS") + 2;

	int i = 0;
	while (true) {
		PlayerInfo info = PlayerInfo();

		ServerInfo serverinfo = ServerInfo();

		int n = sscanf(s,"%127[^:]:%31[^:]:%i:%i:%15[^:]:%i",serverinfo.name,serverinfo.map,&serverinfo.numPlayers,&serverinfo.numMaxPlayers,serverinfo.ip,&serverinfo.port);

		serverinfo.id = i;
		serverinfo.ping = -1;

		if (n == 6) {
			mServers.push_back(serverinfo);
		}
		else {
			break;
		}
		i++;
		s = strstr(s,"\r\n");
		s += 2;
	}

	if (mServers.size() > 0) {
		PingServers(SERVERSSTAGE_SERVERS);
	}
	mHasReceivedServers = true;
	return true;
}

bool GameStateLobby::LoadFavorites()
{
	FILE* file = fopen("data/favorites.txt","r+");

	if (file == NULL) return false;

	char line[32]; 

	mFavoritesCounter = 0;
	while(fgets(line,32,file)) {
		ServerInfo serverinfo = ServerInfo();

		int n = sscanf(line,"%15[^:]:%i",serverinfo.ip,&serverinfo.port);

		if (n == 2) {
			serverinfo.id = mFavoritesCounter;
			strcpy(serverinfo.name,"???");
			strcpy(serverinfo.map,"???");
			serverinfo.numPlayers = 0;
			serverinfo.numMaxPlayers = 0;
			serverinfo.ping = MAXPING;

			mFavorites.push_back(serverinfo);
			mFavoritesListBox->AddItem(new ServerItem(serverinfo));
			mFavoritesCounter++;
		}
	}

	fclose(file);

	return true;
}

bool GameStateLobby::LoadFriends(char* buffer)
{
	char* s;

	s = strstr(buffer,"FRIENDS");
	if (s == NULL) {
		return false;		
	}

	s += strlen("FRIENDS") + 2;
	if (s == NULL) {
		return false;		
	}

	while (true) {
		PlayerInfo info = PlayerInfo();

		int online = 0;
		int n = sscanf(s,"%63[^:]:%31[^:]:%d",info.key,info.name,&online);
		info.online = (online == 1);

		if (n == 3) {
			mFriendsListBox->AddItem(new PlayerItem(info));
		}
		else {
			break;
		}

		s = strstr(s,"\r\n");
		s += 2;
	}
	mFriendsListBox->Sort(PlayerItem::Compare);
	mHasReceivedFriends = true;
	return true;
}

bool GameStateLobby::LoadPlayers(char* buffer)
{
	char* s;

	s = strstr(buffer,"PLAYERS");
	if (s == NULL) {
		return false;		
	}

	s += strlen("PLAYERS") + 2;

	while (true) {
		PlayerInfo info = PlayerInfo();

		int n = sscanf(s,"%63s %31s",info.key,info.name);
		info.online = true;

		if (n == 2) {
			mPlayersListBox->AddItem(new PlayerItem(info));
		}
		else {
			break;
		}

		s = strstr(s,"\r\n");
		s += 2;
	}
	mPlayersListBox->Sort(PlayerItem::Compare);
	mHasReceivedPlayers = true;
	return true;
}

bool GameStateLobby::LoadPlayerInfo(char* buffer)
{
	char* s;

	s = strstr(buffer,"GETINFO");
	if (s == NULL) {
		return false;		
	}

	s += strlen("GETINFO") + 2;

	if (mCurrentPlayerInfo != NULL) {
		UpdateIcon(mPlayerInfoIconTexture,(unsigned char*)&s[0]);
		s += 300;

		char infobuffer[512];
		int online = 0;
		int n = sscanf(s,"%15s %15s %d %15s %d %127[^\r\n] %31s %d %d",
											mPlayerInfoJoinDate,
											mPlayerInfoLoginDate,
											&online,
											mPlayerInfoServerIp,
											&mPlayerInfoServerPort,
											mPlayerInfoServerName,
											mPlayerInfoServerMap,
											&mPlayerInfoKills,
											&mPlayerInfoDeaths);
		for (int i=0; i<9; i++) {
			s = strstr(s,"\r\n") + 2;
		}
		strncpy(infobuffer,s,511);
		infobuffer[511] = '\0';

		mCurrentPlayerInfo->online = (online == 1);
		
		mPlayerInfoTextBox->Clear();
		
		if (n == 9) {
			//strcpy(infobuffer,s);
			mPlayerInfoTextBox->AddText(infobuffer);
		}
	}

	mHasReceivedInfo = true;
	return true;
}

void GameStateLobby::ButtonPressed(int controllerId, int controlId)
{
	switch (controlId)
	{
	case STAGE_NEWS:
		mStage = STAGE_NEWS;
		if (mNewsTextBox->IsEmpty()) {
			char decoding[2000];
			char request[2000];
			sprintf(request,DecodeText(decoding,"148210202219216146205216210208"));
				// /news.html
			strcpy(decoding,"");
			gHttpManager->SendRequest(request);
		}
		break;
	case STAGE_SERVERS:
		mStage = STAGE_SERVERS;
		//mServersStage = SERVERSSTAGE_SERVERS;
		PingServers(mServersStage);
		if (mServers.size() == 0) {
			mHasReceivedServers = false;
			char decoding[2000];
			char request[2000];
			sprintf(request,DecodeText(decoding,"148215202214219201215215148208206215217215202214219201215215147204217209209"));
				// /servers/listservers.html
			strcpy(decoding,"");
			gHttpManager->SendRequest(request);
		}
		break;
	case STAGE_FRIENDS:
		mStage = STAGE_FRIENDS;
		if (mFriendsListBox->IsEmpty()) {
			mHasReceivedFriends = false;
			char decoding[2000];
			char request[2000];
			sprintf(request,DecodeText(decoding,"148197200199212217211216216147209205216216203214206201211200216146205216210208164207202221162137216"),gKey);
				// /accounts/listfriends.html?key=%s
			strcpy(decoding,"");
			gHttpManager->SendRequest(request);
		}
		if (mPlayersListBox->IsEmpty()) {
			mHasReceivedPlayers = false;
			char decoding[2000];
			char request[2000];
			sprintf(request,DecodeText(decoding,"148197200199212217211216216147209205216216213208198221202214216146205216210208"));
				// /accounts/listplayers.html
			strcpy(decoding,"");
			gHttpManager->SendRequest(request);
		}
		break;
	case STAGE_HELP:
		mStage = STAGE_HELP;
		break;
	case -1:
		mParent->SetNextState(GAME_STATE_MENU);
		break;
	}
}

void GameStateLobby::PingServers(int serversStage) {
	SocketClose(mPingSocket);

	mIsPinging = true;
	mPingIndex = 0;
	mPingTimer = 0.0f;
	mHasRequestedPing = false;
	mMaxPing = 200;
	if (serversStage == SERVERSSTAGE_SERVERS) {
		mPingList = &mServers;
		mPingListBox = mServersListBox;
	}
	else if (serversStage == SERVERSSTAGE_FAVORITES) {
		mPingList = &mFavorites;
		mPingListBox = mFavoritesListBox;
	}
	mPingListBox->Clear();
	for (int i=0; i<mPingList->size(); i++) {
		(*mPingList)[i].ping = MAXPING;
	}
}