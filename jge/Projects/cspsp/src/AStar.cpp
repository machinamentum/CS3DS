#include "AStar.h"

//------------------------------------------------------------------------------------------------
AStar::AStar()
{

}

//------------------------------------------------------------------------------------------------
AStar::~AStar()
{
	mNodes.clear();
}

//------------------------------------------------------------------------------------------------
std::vector<Node*> AStar::GetPath(Node* start, Node* end, int randomfactor)
{
	std::vector<Node*> path;
	if (start == NULL) return path;
	if (end == NULL) {
		path.push_back(start);
		return path;
	}
	if (randomfactor < 1) randomfactor = 1;	// avoid rand()%0

	for (unsigned int i=0; i<mNodes.size(); i++) { 
		mNodes[i]->mOpenList = false;
		mNodes[i]->mClosedList = false;
	}

	// The open list stays small (map waypoints), so a linear scan for the best
	// node is much cheaper than re-sorting the whole list every iteration.
	std::vector<Node*> openlist;
	openlist.reserve(mNodes.size()+1);

	start->mParent = start;
	start->G = 0;
	start->H = GetHeuristic(start,end);
	start->F = start->G + start->H;
	start->mOpenList = true;
	openlist.push_back(start);
	
	bool exists = true;
	Node* currentnode;
	while(true) {
		if (openlist.size() == 0) {
			exists = false;
			break;
		}

		// lowest F, ties broken by lowest H (same order as SortByF)
		unsigned int best = 0;
		for (unsigned int i=1; i<openlist.size(); i++) {
			Node* n = openlist[i];
			Node* b = openlist[best];
			if (n->F < b->F || (n->F == b->F && n->H < b->H)) best = i;
		}
		currentnode = openlist[best];

		if (currentnode == end) break; //found end

		openlist[best] = openlist.back();
		openlist.pop_back();
		currentnode->mOpenList = false;
		currentnode->mClosedList = true;

		for (unsigned int i=0; i<currentnode->mConnections.size(); i++) {
			Node* next = currentnode->mConnections[i];
			if (next->mClosedList == true) continue;

			if (next->mOpenList == false) {
				openlist.push_back(next);
				next->mOpenList = true;
				next->mParent = currentnode;
				next->G = GetG(next,currentnode,randomfactor);
				next->H = GetHeuristic(next,end);
				next->F = next->G + next->H;
			}
			else {
				int tempG = GetG(next,currentnode,randomfactor);
				if (tempG < next->G) {
					next->mParent = currentnode;
					next->G = tempG;
					next->F = next->G + next->H;
				}
			}
		}
	}

	if (exists) {
		Node* tempnode = end;
		unsigned int guard = 0;
		while (true) {
			path.push_back(tempnode);

			if (tempnode == start) break;

			tempnode = tempnode->mParent;
			if (tempnode == NULL || ++guard > mNodes.size()+1) break;
		}
	}
	else {
		path.push_back(start);
	}
	return path;
}

//------------------------------------------------------------------------------------------------
Node* AStar::GetClosestNode(Person* person)
{
	Node* node = NULL;
	float distance = -1.0f;
	for (unsigned int i=0; i<mNodes.size(); i++) {
		float dx = mNodes[i]->mX-person->mX;
		float dy = mNodes[i]->mY-person->mY;
		float tempdistance = dx*dx+dy*dy;

		if (tempdistance < distance || distance < 0.0f) {
			/*Line line1(mNodes[i]->mX,mNodes[i]->mY,person->mX,person->mY);

			bool isConnected = true;
			for (unsigned int j=0; j<mMap->mCollisionLines.size(); j++) {
				if (mMap->mCollisionLines[j].people == false) continue;

				Line line2 = mMap->mCollisionLines[j].line;

				Vector2D d;
				if (LineLineIntersect(line1,line2,d)) {
					isConnected = false;
					break;
				}
			}
			if (isConnected) {*/
				distance = tempdistance;
				node = mNodes[i];
			//}
		}
	}
	return node;

}

//------------------------------------------------------------------------------------------------
void AStar::Rebuild(std::vector<Node*>* nodes, Grid* mGrid)
{
	//mMap = map;

	mNodes = *nodes;

	for (unsigned int i=0; i<mNodes.size(); i++) { 
		for (unsigned int j=0; j<mNodes.size(); j++) {
			if (mNodes[i] == mNodes[j]) continue;
			bool isConnected = true;
			isConnected = mGrid->LineOfSight(mNodes[i]->mX,mNodes[i]->mY,mNodes[j]->mX,mNodes[j]->mY,true,true);

			/*Vector2D A(mNodes[i]->mX,mNodes[i]->mY);
			Vector2D B(mNodes[j]->mX,mNodes[j]->mY);
			Line line1(A,B);
			for (int k=0;k<mMap->mCollisionLines.size();k++) {
				if (mMap->mCollisionLines[k].people == false) continue;

				Line line2 = mMap->mCollisionLines[k].line;

				Vector2D d;
				if (LineLineIntersect(line1,line2,d)) {
					isConnected = false;
					break;
				}
			}*/
			if (isConnected) {
				mNodes[i]->mConnections.push_back(mNodes[j]);
			}
		}
	} 
}


//------------------------------------------------------------------------------------------------
int AStar::GetG(Node* node, Node* parent, int randomfactor)
{
	int dx = node->mX-parent->mX;
	int dy = node->mY-parent->mY;
	return (int)sqrtf(dx*dx + dy*dy) + rand()%randomfactor;
}

//------------------------------------------------------------------------------------------------
int AStar::GetHeuristic(Node* start, Node* end)
{
	int dx = abs(start->mX-end->mX);
	int dy = abs(start->mY-end->mY);
	return dx+dy;
}
