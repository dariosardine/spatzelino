// StageTests                       all checks
// StageTests bilder <folder>       screenshots
// StageTests referenz <folder> [<folder>]   render the reference scenarios / compare two folders
#include <cstring>
int stageTests (int, char**);
int stageBilder (int, char**);
int stageReferenz (int, char**);
int main (int n, char** a)
{
    if (n > 1 && std::strcmp (a[1], "bilder") == 0)   return stageBilder (n - 1, a + 1);
    if (n > 1 && std::strcmp (a[1], "referenz") == 0) return stageReferenz (n - 1, a + 1);
    return stageTests (n, a);
}
