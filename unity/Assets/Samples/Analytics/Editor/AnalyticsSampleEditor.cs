using UnityEditor;

namespace Michitai.Samples
{
    [CustomEditor(typeof(AnalyticsSample))]
    public sealed class AnalyticsSampleEditor : Editor
    {
        public override void OnInspectorGUI()
        {
            DrawDefaultInspector();
            var sample = (AnalyticsSample)target;
            if (!AnalyticsSample.ValidHome(sample.homeApi))
                EditorGUILayout.HelpBox("Use a trusted HTTPS game home ending in /api. HTTP is restricted to loopback.", MessageType.Error);
            else
                EditorGUILayout.HelpBox("Use a synthetic test game. Enter credentials only in Play mode.", MessageType.Info);
        }
    }
}
