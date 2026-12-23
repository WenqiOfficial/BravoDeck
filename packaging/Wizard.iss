{ Presentation only. Inno still owns folder validation, navigation and file operations. }
const
  BannerColor = $282523;
  BodyFont = 'Microsoft YaHei UI';

var
  Heading, Subtitle, Notice, LocationLabel, PreparingStatus: TNewStaticText;
  InstalledPath: TNewEdit;
  ChoseDirectory: Boolean;

function CaptionAt(Parent: TWinControl; X, Y, W, H, PointSize: Integer): TNewStaticText;
begin
  Result := TNewStaticText.Create(WizardForm);
  Result.Parent := Parent;
  Result.AutoSize := False;
  Result.ShowAccelChar := False;
  Result.WordWrap := True;
  Result.Font.Name := BodyFont;
  Result.Font.Size := PointSize;
  Result.SetBounds(X, ScaleY(Y), W, ScaleY(H));
end;

procedure CreateBanner(W, H, Margin: Integer);
var
  Banner: TPanel;
  Logo, Wave: TBitmapImage;
  I, X, Y, A: Integer;
  Levels: TArrayOfInteger;
begin
  Banner := TPanel.Create(WizardForm);
  Banner.Parent := WizardForm;
  Banner.StyleElements := [];
  Banner.BevelOuter := bvNone;
  Banner.Color := BannerColor;
  Banner.SetBounds(0, 0, W, H);

  Logo := TBitmapImage.Create(Banner);
  Logo.Parent := Banner;
  Logo.SetBounds(Margin, (H - ScaleY(52)) div 2, ScaleY(52), ScaleY(52));
  Logo.Stretch := True;
  ExtractTemporaryFile('BravoDeck.ico');
  InitializeBitmapImageFromIcon(Logo, ExpandConstant('{tmp}\BravoDeck.ico'), BannerColor, [64, 128, 256]);

  X := Logo.Left + Logo.Width + ScaleX(16);
  Heading := CaptionAt(Banner, X, 18, W - X - ScaleX(160), 34, 16);
  Heading.StyleElements := [];
  Heading.Color := BannerColor;
  Heading.Font.Color := clWhite;
  Heading.Font.Style := [fsBold];
  Subtitle := CaptionAt(Banner, X, 54, Heading.Width, 25, 10);
  Subtitle.StyleElements := [];
  Subtitle.Color := BannerColor;
  Subtitle.Font.Color := $D6D3D0;

  { Draw the level bars once at the wizard's DPI. }
  Levels := [2, 4, 6, 3, 8, 11, 6, 14, 18, 10, 16, 25, 19, 10, 13, 6, 10, 14, 8, 5, 9, 4, 3, 6, 3, 2];
  Wave := TBitmapImage.Create(Banner);
  Wave.Parent := Banner;
  Wave.SetBounds(W - Margin - ScaleX(130), 0, ScaleX(130), H);
  Wave.Bitmap.Width := Wave.Width;
  Wave.Bitmap.Height := H;
  with Wave.Bitmap.Canvas do begin
    Brush.Color := BannerColor;
    Pen.Color := BannerColor;
    Rectangle(0, 0, Wave.Width + 1, H + 1);
    Y := H div 2;
    for I := 0 to GetArrayLength(Levels) - 1 do begin
      A := Levels[I];
      X := ScaleX(I * 5);
      Brush.Color := $304364 + A * $000306;
      Pen.Color := Brush.Color;
      Rectangle(X, Y - ScaleY(A), X + ScaleX(3), Y + ScaleY(A));
    end;
  end;
end;

function ScopeText: String;
begin
  if IsAdminInstallMode then Result := '所有用户' else Result := '仅当前用户';
end;

procedure SetupButton(Button: TNewButton; Right, Top: Integer);
begin
  Button.Font.Name := BodyFont;
  Button.Font.Size := 10;
  Button.SetBounds(Right - ScaleX(100), Top, ScaleX(100), ScaleY(32));
end;

procedure InitializeWizard;
var
  W, H, Margin, Top, Bottom, Body, Line: Integer;
begin
  with WizardForm do begin
    ClientHeight := ScaleY(332);
    W := ClientWidth;
    H := ClientHeight;
    Margin := ScaleX(28);
    Top := ScaleY(94);
    Bottom := H - ScaleY(64);
    Body := W - 2 * Margin;
    MainPanel.Hide;
    Bevel1.Hide;
    WizardBitmapImage2.Hide;
    OuterNotebook.SetBounds(0, Top, W, Bottom - Top);
    InnerNotebook.SetBounds(Margin, 0, Body, Bottom - Top);
    Bevel.Top := Bottom;
    CreateBanner(W, Top, Margin);

    Line := Bottom + ScaleY(16);
    SetupButton(CancelButton, W - Margin, Line);
    SetupButton(NextButton, CancelButton.Left - ScaleX(10), Line);
    SetupButton(BackButton, Margin + ScaleX(100), Line);

    SelectDirBitmapImage.Hide;
    SelectDirBrowseLabel.Hide;
    SelectDirLabel.Font.Name := BodyFont;
    SelectDirLabel.Font.Size := 10;
    SelectDirLabel.Font.Style := [fsBold];
    SelectDirLabel.SetBounds(0, ScaleY(24), Body, ScaleY(24));
    DirEdit.Font.Name := BodyFont;
    DirEdit.Font.Size := 10;
    SetupButton(DirBrowseButton, Body, ScaleY(56));
    DirEdit.SetBounds(0, 0, DirBrowseButton.Left - ScaleX(10), ScaleY(30));
    DirEdit.Top := DirBrowseButton.Top + (DirBrowseButton.Height - DirEdit.Height) div 2;
    DiskSpaceLabel.SetBounds(0, ScaleY(105), Body, ScaleY(24));
    DiskSpaceLabel.Font.Name := BodyFont;
    DiskSpaceLabel.Font.Size := 10;

    ReadyLabel.Hide;
    LocationLabel := CaptionAt(ReadyPage, 0, 24, Body, 24, 10);
    LocationLabel.Font.Style := [fsBold];
    InstalledPath := TNewEdit.Create(WizardForm);
    InstalledPath.Parent := ReadyPage;
    InstalledPath.ReadOnly := True;
    InstalledPath.Font.Name := BodyFont;
    InstalledPath.Font.Size := 10;
    InstalledPath.SetBounds(0, DirEdit.Top, Body, DirEdit.Height);
    Notice := CaptionAt(ReadyPage, 0, 105, Body, 58, 10);

    PreparingStatus := CaptionAt(PreparingPage, 0, 58, Body, 52, 10);
    PreparingLabel.Top := ScaleY(12);
    PreparingLabel.Font.Name := BodyFont;
    PreparingLabel.Font.Size := 10;
    FilenameLabel.Hide;
    StatusLabel.Font.Name := BodyFont;
    StatusLabel.Font.Size := 10;
    StatusLabel.SetBounds(0, ScaleY(48), Body, ScaleY(30));
    ProgressGauge.SetBounds(0, ScaleY(86), Body, ScaleY(12));
    FinishedHeadingLabel.Hide;
    FinishedLabel.Font.Name := BodyFont;
    FinishedLabel.Font.Size := 11;
    RunList.Font.Name := BodyFont;
    RunList.Font.Size := 10;
  end;
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := False;
  if (PageID = wpReady) and ChoseDirectory then begin
    DetectInstall;
    Result := Mode = imNew;
  end;
end;

function Operation: String;
begin
  case Mode of
    imUpdate: Result := '更新';
    imRepair: Result := '修复';
  else
    Result := '安装';
  end;
end;

procedure ShowSummary;
begin
  DetectInstall;
  WizardForm.ReadyMemo.Hide;
  Heading.Caption := Operation + ' BravoDeck';
  if Mode = imUpdate then
    Subtitle.Caption := '版本 ' + PreviousVersion + '   →   {#AppVersion}';
  LocationLabel.Caption := '安装位置  ·  ' + ScopeText;
  InstalledPath.Text := WizardDirValue;
  WizardForm.NextButton.Caption := Operation;
  case Mode of
    imNew:
      Notice.Caption := '安装完成后，可从开始菜单打开 BravoDeck。';
    imUpdate, imRepair:
      Notice.Caption := Operation + '时将自动关闭 BravoDeck，保留你的设置和声卡驱动。';
    imNewer: begin
      Heading.Caption := '已安装较新版本';
      Subtitle.Caption := '当前版本 ' + PreviousVersion + '    安装包 {#AppVersion}';
      Notice.Caption := '已保留当前版本。如需修复，请使用与当前版本相同的安装包。';
      { Silent installs must reach PrepareToInstall for the failure exit code. }
      if not WizardSilent then begin
        WizardForm.ActiveControl := WizardForm.CancelButton;
        WizardForm.NextButton.Hide;
        WizardForm.CancelButton.Caption := '关闭';
      end;
    end;
  end;
end;

procedure ShowPreparing;
begin
  with WizardForm do begin
    PreparingStatus.Visible := not PreparingLabel.Visible;
    if PreparingStatus.Visible then begin
      Heading.Caption := '准备' + Operation;
      if Mode = imNew then
        PreparingStatus.Caption := '正在检查安装位置…'
      else
        PreparingStatus.Caption := '正在等待 BravoDeck 退出…';
    end else if PreparingYesRadio.Visible then begin
      Heading.Caption := '需要重启 Windows';
      PreparingErrorBitmapImage.Top := PreparingLabel.Top + ScaleY(2);
      PreparingNoRadio.Checked := True;
    end else begin
      Heading.Caption := '暂时无法' + Operation;
      PreparingLabel.Top := ScaleY(36);
      PreparingErrorBitmapImage.Top := PreparingLabel.Top + ScaleY(2);
      NextButton.Hide;
      BackButton.Caption := '返回';
      CancelButton.Caption := '关闭';
    end;
  end;
end;

procedure ShowFinished;
var
  Margin, Body: Integer;
begin
  { Inno repositions the run list when it fills the final page. }
  with WizardForm do begin
    Margin := InnerNotebook.Left;
    Body := InnerNotebook.Width;
    Heading.Caption := Operation + '完成';
    Subtitle.Caption := 'BravoDeck {#AppVersion}';
    NextButton.Left := CancelButton.Left;
    FinishedLabel.SetBounds(Margin, ScaleY(35), Body, ScaleY(48));
    if YesRadio.Visible then begin
      YesRadio.SetBounds(Margin, ScaleY(86), Body, ScaleY(24));
      NoRadio.SetBounds(Margin, ScaleY(114), Body, ScaleY(24));
      NoRadio.Checked := True;
    end else begin
      if Mode = imNew then
        FinishedLabel.Caption := 'BravoDeck 已安装，可从开始菜单打开。'
      else
        FinishedLabel.Caption := 'BravoDeck 已' + Operation + '，你的设置已保留。';
      RunList.SetBounds(Margin, ScaleY(90), Body, ScaleY(48));
    end;
  end;
end;

procedure CurPageChanged(CurPageID: Integer);
begin
  Subtitle.Caption := '版本 {#AppVersion}   ·   Windows x64';
  case CurPageID of
    wpSelectDir: begin
      ChoseDirectory := True;
      Heading.Caption := '安装 BravoDeck';
      WizardForm.SelectDirLabel.Caption := '安装位置  ·  ' + ScopeText;
      WizardForm.NextButton.Caption := '安装';
    end;
    wpReady: ShowSummary;
    wpPreparing: ShowPreparing;
    wpInstalling: Heading.Caption := '正在' + Operation + ' BravoDeck';
    wpFinished: ShowFinished;
  end;
end;

procedure CancelButtonClick(CurPageID: Integer; var Cancel, Confirm: Boolean);
begin
  if CurPageID in [wpSelectDir, wpReady, wpPreparing] then Confirm := False;
end;
