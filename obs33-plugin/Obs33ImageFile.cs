using System.Runtime.InteropServices;
using ObsInterop;

namespace xObsAsyncImageSource;

// OBS 33 libobs/graphics/image-file.h. NetObsBindings 32 does not expose this API.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct gs_image_file_ex
{
  public gs_texture* texture;
  public gs_color_format format;
  public uint cx;
  public uint cy;
  public byte is_animated_gif;
  public byte frame_updated;
  public byte loaded;
  public void* internal_data;
  public ulong cur_time;
  public int cur_frame;
  public int cur_loop;
  public byte* texture_data;
  public ulong mem_usage;
  public gs_image_alpha_mode alpha_mode;
  public gs_color_space space;
}

internal static unsafe class Obs33ImageFile
{
  [DllImport("obs", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
  public static extern void gs_image_file_ex_init(gs_image_file_ex* image, sbyte* file, gs_image_alpha_mode alpha);

  [DllImport("obs", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
  public static extern void gs_image_file_ex_free(gs_image_file_ex* image);

  [DllImport("obs", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
  public static extern void gs_image_file_ex_init_texture(gs_image_file_ex* image);

  [DllImport("obs", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
  public static extern byte gs_image_file_ex_tick(gs_image_file_ex* image, ulong elapsedTimeNs);

  [DllImport("obs", CallingConvention = CallingConvention.Cdecl, ExactSpelling = true)]
  public static extern void gs_image_file_ex_update_texture(gs_image_file_ex* image);
}
