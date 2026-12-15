using System.Reflection;

namespace ObsImageSourceConverter;

internal static class Program
{
    internal static readonly string Release = Assembly.GetExecutingAssembly().GetName().Version!.ToString(3);

    [STAThread]
    private static void Main(string[] args)
    {
        ApplicationConfiguration.Initialize();
        Application.Run(new ConverterForm(args.FirstOrDefault()));
    }
}
